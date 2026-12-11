using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Threading;
using System.Xml;
using System.Xml.Linq;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal static class XlsxLocaleWorkbookWriter
{
    private static readonly XNamespace MainNamespace = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
    private static readonly XNamespace OfficeRelationshipNamespace = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
    private static readonly XNamespace PackageRelationshipNamespace = "http://schemas.openxmlformats.org/package/2006/relationships";
    private static readonly XNamespace ContentTypesNamespace = "http://schemas.openxmlformats.org/package/2006/content-types";
    private static readonly XNamespace XmlNamespace = XNamespace.Xml;

    public static void MergeToFile(
        string baseWorkbookPath,
        string overlayWorkbookPath,
        string destinationPath,
        PluginLocalizer localizer,
        CancellationToken cancellationToken)
    {
        IReadOnlyList<LocaleWorksheetData> baseSheets = XlsxLocaleWorkbookReader.ReadStructured(
            baseWorkbookPath,
            localizer,
            cancellationToken);
        IReadOnlyList<LocaleWorksheetData> overlaySheets = XlsxLocaleWorkbookReader.ReadStructured(
            overlayWorkbookPath,
            localizer,
            cancellationToken);

        List<string> allLanguages = new List<string>();
        HashSet<string> seenLanguages = new HashSet<string>(StringComparer.Ordinal);
        foreach (LocaleWorksheetData sheet in baseSheets.Concat(overlaySheets))
        {
            foreach (string language in sheet.Languages)
            {
                if (seenLanguages.Add(language))
                    allLanguages.Add(language);
            }
        }

        List<MutableWorksheet> mergedSheets = new List<MutableWorksheet>();
        Dictionary<string, MutableWorksheet> sheetsByName =
            new Dictionary<string, MutableWorksheet>(StringComparer.OrdinalIgnoreCase);
        Dictionary<string, Dictionary<string, string>> rowsById =
            new Dictionary<string, Dictionary<string, string>>(StringComparer.Ordinal);

        MutableWorksheet getOrCreateSheet(string name)
        {
            if (sheetsByName.TryGetValue(name, out MutableWorksheet? existing))
                return existing;
            MutableWorksheet created = new MutableWorksheet(name);
            sheetsByName[name] = created;
            mergedSheets.Add(created);
            return created;
        }

        foreach (LocaleWorksheetData baseSheet in baseSheets)
        {
            cancellationToken.ThrowIfCancellationRequested();
            MutableWorksheet targetSheet = getOrCreateSheet(baseSheet.Name);
            foreach (LocaleWorksheetRow row in baseSheet.Rows)
            {
                if (rowsById.TryGetValue(row.Id, out Dictionary<string, string>? existingValues))
                {
                    ApplyValues(existingValues, row.Values);
                }
                else
                {
                    Dictionary<string, string> copy = new Dictionary<string, string>(row.Values, StringComparer.Ordinal);
                    rowsById[row.Id] = copy;
                    targetSheet.Rows.Add(new LocaleWorksheetRow(row.Id, copy));
                }
            }
        }

        foreach (LocaleWorksheetData overlaySheet in overlaySheets)
        {
            cancellationToken.ThrowIfCancellationRequested();
            MutableWorksheet targetSheet = getOrCreateSheet(overlaySheet.Name);
            foreach (LocaleWorksheetRow row in overlaySheet.Rows)
            {
                if (rowsById.TryGetValue(row.Id, out Dictionary<string, string>? existingValues))
                {
                    ApplyValues(existingValues, row.Values);
                }
                else
                {
                    Dictionary<string, string> copy = new Dictionary<string, string>(row.Values, StringComparer.Ordinal);
                    rowsById[row.Id] = copy;
                    targetSheet.Rows.Add(new LocaleWorksheetRow(row.Id, copy));
                }
            }
        }

        WriteWorkbook(destinationPath, allLanguages, mergedSheets, cancellationToken);
    }

    private static void ApplyValues(
        Dictionary<string, string> target,
        IReadOnlyDictionary<string, string> source)
    {
        foreach (KeyValuePair<string, string> pair in source)
        {
            if (!string.IsNullOrEmpty(pair.Value) || !target.ContainsKey(pair.Key))
                target[pair.Key] = pair.Value;
        }
    }

    private static void WriteWorkbook(
        string destinationPath,
        IReadOnlyList<string> languages,
        IReadOnlyList<MutableWorksheet> sheets,
        CancellationToken cancellationToken)
    {
        FilePersistence.WriteAtomic(destinationPath, stream =>
        {
            using ZipArchive archive = new ZipArchive(stream, ZipArchiveMode.Create, leaveOpen: true);
            WriteXmlEntry(archive, "[Content_Types].xml", BuildContentTypes(sheets.Count));
            WriteXmlEntry(archive, "_rels/.rels", BuildRootRelationships());
            WriteXmlEntry(archive, "xl/workbook.xml", BuildWorkbookXml(sheets));
            WriteXmlEntry(archive, "xl/_rels/workbook.xml.rels", BuildWorkbookRelationships(sheets.Count));
            WriteXmlEntry(archive, "xl/styles.xml", BuildStylesXml());

            for (int index = 0; index < sheets.Count; index++)
            {
                cancellationToken.ThrowIfCancellationRequested();
                string entryPath = "xl/worksheets/sheet" + (index + 1).ToString(CultureInfo.InvariantCulture) + ".xml";
                WriteXmlEntry(archive, entryPath, BuildWorksheetXml(languages, sheets[index].Rows));
            }
        });
    }

    private static XDocument BuildContentTypes(int sheetCount)
    {
        XElement root = new XElement(ContentTypesNamespace + "Types",
            new XElement(ContentTypesNamespace + "Default",
                new XAttribute("Extension", "rels"),
                new XAttribute("ContentType", "application/vnd.openxmlformats-package.relationships+xml")),
            new XElement(ContentTypesNamespace + "Default",
                new XAttribute("Extension", "xml"),
                new XAttribute("ContentType", "application/xml")),
            new XElement(ContentTypesNamespace + "Override",
                new XAttribute("PartName", "/xl/workbook.xml"),
                new XAttribute("ContentType", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml")),
            new XElement(ContentTypesNamespace + "Override",
                new XAttribute("PartName", "/xl/styles.xml"),
                new XAttribute("ContentType", "application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml")));
        for (int index = 1; index <= sheetCount; index++)
        {
            root.Add(new XElement(ContentTypesNamespace + "Override",
                new XAttribute("PartName", "/xl/worksheets/sheet" + index.ToString(CultureInfo.InvariantCulture) + ".xml"),
                new XAttribute("ContentType", "application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml")));
        }
        return new XDocument(new XDeclaration("1.0", "utf-8", "yes"), root);
    }

    private static XDocument BuildRootRelationships()
    {
        return new XDocument(
            new XDeclaration("1.0", "utf-8", "yes"),
            new XElement(PackageRelationshipNamespace + "Relationships",
                new XElement(PackageRelationshipNamespace + "Relationship",
                    new XAttribute("Id", "rId1"),
                    new XAttribute("Type", "http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument"),
                    new XAttribute("Target", "xl/workbook.xml"))));
    }

    private static XDocument BuildWorkbookXml(IReadOnlyList<MutableWorksheet> sheets)
    {
        XElement sheetsElement = new XElement(MainNamespace + "sheets");
        for (int index = 0; index < sheets.Count; index++)
        {
            string sheetId = (index + 1).ToString(CultureInfo.InvariantCulture);
            sheetsElement.Add(new XElement(MainNamespace + "sheet",
                new XAttribute("name", sheets[index].Name),
                new XAttribute("sheetId", sheetId),
                new XAttribute(OfficeRelationshipNamespace + "id", "rId" + sheetId)));
        }
        XElement workbook = new XElement(MainNamespace + "workbook",
            new XAttribute(XNamespace.Xmlns + "r", OfficeRelationshipNamespace.NamespaceName),
            sheetsElement);
        return new XDocument(new XDeclaration("1.0", "utf-8", "yes"), workbook);
    }

    private static XDocument BuildWorkbookRelationships(int sheetCount)
    {
        XElement root = new XElement(PackageRelationshipNamespace + "Relationships");
        for (int index = 1; index <= sheetCount; index++)
        {
            string id = index.ToString(CultureInfo.InvariantCulture);
            root.Add(new XElement(PackageRelationshipNamespace + "Relationship",
                new XAttribute("Id", "rId" + id),
                new XAttribute("Type", "http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet"),
                new XAttribute("Target", "worksheets/sheet" + id + ".xml")));
        }
        root.Add(new XElement(PackageRelationshipNamespace + "Relationship",
            new XAttribute("Id", "rId" + (sheetCount + 1).ToString(CultureInfo.InvariantCulture)),
            new XAttribute("Type", "http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles"),
            new XAttribute("Target", "styles.xml")));
        return new XDocument(new XDeclaration("1.0", "utf-8", "yes"), root);
    }

    private static XDocument BuildStylesXml()
    {
        XElement styleSheet = new XElement(MainNamespace + "styleSheet",
            new XElement(MainNamespace + "fonts", new XAttribute("count", "1"),
                new XElement(MainNamespace + "font")),
            new XElement(MainNamespace + "fills", new XAttribute("count", "1"),
                new XElement(MainNamespace + "fill",
                    new XElement(MainNamespace + "patternFill", new XAttribute("patternType", "none")))),
            new XElement(MainNamespace + "borders", new XAttribute("count", "1"),
                new XElement(MainNamespace + "border")),
            new XElement(MainNamespace + "cellStyleXfs", new XAttribute("count", "1"),
                new XElement(MainNamespace + "xf",
                    new XAttribute("numFmtId", "0"),
                    new XAttribute("fontId", "0"),
                    new XAttribute("fillId", "0"),
                    new XAttribute("borderId", "0"))),
            new XElement(MainNamespace + "cellXfs", new XAttribute("count", "1"),
                new XElement(MainNamespace + "xf",
                    new XAttribute("numFmtId", "0"),
                    new XAttribute("fontId", "0"),
                    new XAttribute("fillId", "0"),
                    new XAttribute("borderId", "0"),
                    new XAttribute("xfId", "0"))));
        return new XDocument(new XDeclaration("1.0", "utf-8", "yes"), styleSheet);
    }

    private static XDocument BuildWorksheetXml(
        IReadOnlyList<string> languages,
        IReadOnlyList<LocaleWorksheetRow> rows)
    {
        XElement sheetData = new XElement(MainNamespace + "sheetData");
        XElement headerRow = new XElement(MainNamespace + "row", new XAttribute("r", "1"));
        headerRow.Add(CreateInlineStringCell(1, 1, "ID"));
        for (int index = 0; index < languages.Count; index++)
            headerRow.Add(CreateInlineStringCell(index + 2, 1, languages[index]));
        sheetData.Add(headerRow);

        for (int rowIndex = 0; rowIndex < rows.Count; rowIndex++)
        {
            int excelRow = rowIndex + 2;
            LocaleWorksheetRow row = rows[rowIndex];
            XElement rowElement = new XElement(MainNamespace + "row",
                new XAttribute("r", excelRow.ToString(CultureInfo.InvariantCulture)));
            rowElement.Add(CreateInlineStringCell(1, excelRow, row.Id));
            for (int colIndex = 0; colIndex < languages.Count; colIndex++)
            {
                if (row.Values.TryGetValue(languages[colIndex], out string? value) &&
                    !string.IsNullOrEmpty(value))
                {
                    rowElement.Add(CreateInlineStringCell(colIndex + 2, excelRow, value));
                }
            }
            sheetData.Add(rowElement);
        }

        XElement worksheet = new XElement(MainNamespace + "worksheet", sheetData);
        return new XDocument(new XDeclaration("1.0", "utf-8", "yes"), worksheet);
    }

    private static XElement CreateInlineStringCell(int columnNumber, int rowNumber, string value)
    {
        string cellReference = ColumnName(columnNumber) + rowNumber.ToString(CultureInfo.InvariantCulture);
        XElement textElement = new XElement(MainNamespace + "t", SanitizeXmlText(value));
        if (value.Length > 0 && (char.IsWhiteSpace(value[0]) || char.IsWhiteSpace(value[^1])))
            textElement.SetAttributeValue(XmlNamespace + "space", "preserve");
        return new XElement(MainNamespace + "c",
            new XAttribute("r", cellReference),
            new XAttribute("t", "inlineStr"),
            new XElement(MainNamespace + "is", textElement));
    }

    private static string SanitizeXmlText(string value)
    {
        foreach (char character in value)
        {
            if (!XmlConvert.IsXmlChar(character))
            {
                StringBuilder builder = new StringBuilder(value.Length);
                foreach (char candidate in value)
                {
                    if (XmlConvert.IsXmlChar(candidate))
                        builder.Append(candidate);
                }
                return builder.ToString();
            }
        }
        return value;
    }

    private static string ColumnName(int columnNumber)
    {
        StringBuilder builder = new StringBuilder();
        int current = columnNumber;
        while (current > 0)
        {
            int remainder = (current - 1) % 26;
            builder.Insert(0, (char)('A' + remainder));
            current = (current - 1) / 26;
        }
        return builder.ToString();
    }

    private static void WriteXmlEntry(ZipArchive archive, string entryPath, XDocument document)
    {
        ZipArchiveEntry entry = archive.CreateEntry(entryPath, CompressionLevel.Optimal);
        using Stream entryStream = entry.Open();
        XmlWriterSettings settings = new XmlWriterSettings
        {
            Encoding = new UTF8Encoding(false),
            Indent = false,
            OmitXmlDeclaration = false,
            NewLineHandling = NewLineHandling.None,
        };
        using XmlWriter writer = XmlWriter.Create(entryStream, settings);
        document.Save(writer);
    }

    private sealed class MutableWorksheet
    {
        public MutableWorksheet(string name)
        {
            Name = name;
        }

        public string Name { get; }
        public List<LocaleWorksheetRow> Rows { get; } = new List<LocaleWorksheetRow>();
    }
}
