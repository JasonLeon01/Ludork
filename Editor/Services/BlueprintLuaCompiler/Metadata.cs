using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json.Nodes;
using static Ludork.Plugin.Abstractions.LuaStringLiteral;

namespace Ludork.Services;

internal sealed partial class BlueprintLuaCompiler
{
    private string writeMetadata(bool mixin)
    {
        StringBuilder meta = new(Header);
        meta.Append("local _METADATA = {\n    ").Append(field(typeName)).Append(" = {\n");
        List<BlueprintFieldMetadata> fields = [];
        if (isClass)
        {
            string parent = source["parent"]!.GetValue<string>().Trim();
            LuaTypeReference baseType = BlueprintReference.IsReference(parent)
                ? new LuaTypeReference(BlueprintReference.ToReference(parent),
                    BlueprintReference.NormalizeKey(parent).Split('/')[^1])
                : metadata.GetRuntimeClassType(parent)?.Type ?? LuaTypeReference.Parse(parent);
            meta.Append("        moduleReturn = true,\n        bases = {").Append(typeReference(baseType)).Append("},\n");
            if (mixin && source["attrs"]?["scriptPath"] is JsonValue scriptPath
                && metadata.LoadScriptMixinMetadata(scriptPath.GetValue<string>()) is LuaTypeMetadata local)
                fields.AddRange(local.Attrs.Select(name => local.Fields[name]));
            if (source["attrDefs"] is JsonObject declarations)
            {
                BlueprintAttributeSchema schema = new(metadata);
                foreach ((string name, JsonNode? value) in declarations.OrderBy(entry => entry.Key, StringComparer.Ordinal))
                    fields.Add(schema.ReadDefinition(BlueprintReference.ToReference(key), name, value));
            }
        }
        meta.Append("        attrs = ").Append(array(fields.Select(attr => Quote(attr.Name)))).Append(",\n");
        foreach (BlueprintFieldMetadata attr in fields)
        {
            checkMetadataName(attr.Name);
            meta.Append("        ").Append(field(attr.Name)).Append(" = { type = ").Append(schemaLiteral(attr.Type.Schema));
            if (attr.DeclaringType.ModuleName is string module && module.StartsWith("Mixins.", StringComparison.Ordinal))
                meta.Append(", module = ").Append(Quote(module));
            if (attr.HasDefaultValue)
                meta.Append(", default = ").Append(literal(attr.DefaultValue, "nil"));
            else if (source["attrDefs"]?[attr.Name] is not null && source["attrs"]?[attr.Name] is JsonNode value)
                meta.Append(", default = ").Append(literal(value, "nil"));
            if (attr.Component)
                meta.Append(", component = true");
            if (attr.Meta.Count > 0)
                meta.Append(", Meta = ").Append(literal(attr.Meta, "nil"));
            meta.Append(" },\n");
        }
        return meta.Append(signatures).Append("    },\n}\n\nreturn _METADATA\n").ToString();
    }

    private void checkMetadataName(string name)
    {
        if (name is "attrs" or "bases" or "moduleReturn" or "Meta")
            throw new InvalidDataException($"{section}/{key}: '{name}' conflicts with a metadata field");
    }

    private void writeSignature(string name, IReadOnlyList<BlueprintGraphEventParameterDefinition> parameters,
        LuaNodeMemberMetadata? inherited)
    {
        checkMetadataName(name);
        if (isClass && (BlueprintAttributeSchema.IsReservedName(name)
            || source["attrs"] is JsonObject attrs && attrs.ContainsKey(name)
            || source["attrDefs"] is JsonObject definitions && definitions.ContainsKey(name)))
            throw new InvalidDataException($"{section}/{key}: event '{name}' conflicts with a class field");
        string args = orderedTypes(parameters.Select(arg => (arg.Name, LuaMetadataType.Parse(arg.TypeName))));
        string returns = inherited is null ? "{}" : orderedTypes(inherited.Returns.Select(arg => (arg.Name, arg.Type.Schema)));
        signatures.Append("        ").Append(field(name)).Append(" = {\n")
            .Append("            type = ").Append(isClass ? "\"event\"" : "\"function\"").Append(",\n")
            .Append("            parameters = ").Append(args).Append(",\n")
            .Append("            [\"return\"] = ").Append(returns).Append(",\n")
            .Append("            ExecSplit = { \"default\", default = \"nil\" },\n")
            .Append("        },\n");
    }

    private static string orderedTypes(IEnumerable<(string Name, LuaMetadataType Schema)> entries)
    {
        List<string> names = [];
        List<string> types = [];
        foreach ((string name, LuaMetadataType schema) in entries)
        {
            names.Add(Quote(name));
            types.Add($"{field(name)} = {schemaLiteral(schema)}");
        }
        return array(names.Concat(types));
    }

    private static string schemaLiteral(LuaMetadataType schema)
    {
        return schema.Kind switch
        {
            LuaMetadataTypeKind.Named when schema.Name.Contains('.') && !schema.Name.StartsWith("sf.", StringComparison.Ordinal)
                => typeReference(LuaTypeReference.Parse(schema.Name)),
            LuaMetadataTypeKind.List => "{ list = " + schemaLiteral(schema.Arguments[0]) + " }",
            LuaMetadataTypeKind.Dictionary => "{ dict = " + schemaLiteral(schema.Arguments[1])
                + (schema.Arguments[0].Kind == LuaMetadataTypeKind.Enum
                    ? ", key = " + schemaLiteral(schema.Arguments[0]) : string.Empty) + " }",
            LuaMetadataTypeKind.Tuple or LuaMetadataTypeKind.Union =>
                "{ " + (schema.Kind == LuaMetadataTypeKind.Tuple ? "tuple" : "union")
                + " = " + array(schema.Arguments.Select(schemaLiteral)) + " }",
            _ => literal(schema.ToSchema(), "nil"),
        };
    }

    private static string typeReference(LuaTypeReference type) => type.ModuleName is null
        ? Quote(type.TypeName) : array([Quote(type.ModuleName), Quote(type.TypeName)]);
}
