using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Xml;
using System.Xml.Linq;

namespace Ludork.Services;

internal sealed class UsbMuxClient(UnixDomainSocketEndPoint endpoint)
{
    private const int HeaderLength = 16;
    private const int MaximumLength = 1024 * 1024;

    internal static string Identifier(string serial) => serial.Replace("-", "", StringComparison.Ordinal);

    public async Task<Dictionary<string, uint>> ListAsync(CancellationToken token)
    {
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(3));
        XElement response;
        try
        {
            using NetworkStream stream = await openAsync(timeout.Token).ConfigureAwait(false);
            response = await requestAsync(stream, "ListDevices", timeout.Token).ConfigureAwait(false);
        }
        catch (OperationCanceledException error) when (!token.IsCancellationRequested)
        {
            throw new TimeoutException(null, error);
        }
        XElement? list = field(response, "DeviceList");
        if (list?.Name != "array")
            throw new InvalidDataException();
        Dictionary<string, uint> devices = new(StringComparer.OrdinalIgnoreCase);
        HashSet<uint> handles = [];
        foreach (XElement item in list.Elements("dict"))
        {
            XElement? properties = field(item, "Properties");
            if (properties?.Name != "dict" || field(properties, "ConnectionType")?.Value != "USB")
                continue;
            string serial = Identifier(field(properties, "SerialNumber")?.Value ?? "");
            if (serial.Length == 0 || !integer(item, "DeviceID", out uint handle) || handle == 0
                || !handles.Add(handle) || !devices.TryAdd(serial, handle))
                throw new InvalidDataException();
        }
        return devices;
    }

    public async Task<Stream> ConnectAsync(string serial, uint handle, int port, CancellationToken token)
    {
        Dictionary<string, uint> devices = await ListAsync(token).ConfigureAwait(false);
        if (!devices.TryGetValue(serial, out uint current) || current != handle)
            throw new IOException(PerformanceDevices.Message("PERFORMANCE_DEVICES_NOT_READY", "iOS"));
        NetworkStream stream = await openAsync(token).ConfigureAwait(false);
        try
        {
            XElement response = await requestAsync(stream, "Connect", token,
                new XElement("key", "DeviceID"), new XElement("integer", handle),
                new XElement("key", "PortNumber"), new XElement("integer", BinaryPrimitives.ReverseEndianness((ushort)port)))
                .ConfigureAwait(false);
            if (field(response, "MessageType")?.Value != "Result" || !integer(response, "Number", out uint result))
                throw new InvalidDataException();
            if (result == 3)
                throw new SocketException((int)SocketError.ConnectionRefused);
            if (result != 0)
                throw new IOException(PerformanceDevices.Message(result == 2
                    ? "PERFORMANCE_DEVICES_NOT_READY" : "PERFORMANCE_DEVICES_CONNECT_FAILED", "iOS"));
            return stream;
        }
        catch
        {
            stream.Dispose();
            throw;
        }
    }

    private async Task<NetworkStream> openAsync(CancellationToken token)
    {
        Socket socket = new(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified);
        try
        {
            await socket.ConnectAsync(endpoint, token).ConfigureAwait(false);
            return new NetworkStream(socket, true);
        }
        catch
        {
            socket.Dispose();
            throw;
        }
    }

    private static async Task<XElement> requestAsync(NetworkStream stream, string type, CancellationToken token,
        params XElement[] fields)
    {
        XElement request = new("plist", new XAttribute("version", "1.0"), new XElement("dict",
            new XElement("key", "MessageType"), new XElement("string", type),
            new XElement("key", "ProgName"), new XElement("string", "Ludork"),
            new XElement("key", "kLibUSBMuxVersion"), new XElement("integer", 3), fields));
        byte[] payload = Encoding.UTF8.GetBytes(request.ToString(SaveOptions.DisableFormatting));
        byte[] header = new byte[HeaderLength];
        BinaryPrimitives.WriteInt32LittleEndian(header, HeaderLength + payload.Length);
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(4), 1);
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(8), 8);
        BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(12), 1);
        await stream.WriteAsync(header, token).ConfigureAwait(false);
        await stream.WriteAsync(payload, token).ConfigureAwait(false);
        await stream.ReadExactlyAsync(header, token).ConfigureAwait(false);
        int length = BinaryPrimitives.ReadInt32LittleEndian(header);
        if (length <= HeaderLength || length > MaximumLength
            || BinaryPrimitives.ReadInt32LittleEndian(header.AsSpan(4)) != 1
            || BinaryPrimitives.ReadInt32LittleEndian(header.AsSpan(8)) != 8
            || BinaryPrimitives.ReadInt32LittleEndian(header.AsSpan(12)) != 1)
            throw new InvalidDataException();
        byte[] response = new byte[length - HeaderLength];
        await stream.ReadExactlyAsync(response, token).ConfigureAwait(false);
        using MemoryStream content = new(response);
        using XmlReader reader = XmlReader.Create(content, new XmlReaderSettings
        {
            DtdProcessing = DtdProcessing.Ignore,
            XmlResolver = null,
            MaxCharactersInDocument = MaximumLength,
        });
        XElement root = XElement.Load(reader);
        if (root.Name != "plist" || root.Attribute("version")?.Value != "1.0" || root.Element("dict") is not XElement result)
            throw new InvalidDataException();
        return result;
    }

    private static XElement? field(XElement dictionary, string key) =>
        dictionary.Elements("key").FirstOrDefault(item => item.Value == key)?.ElementsAfterSelf().FirstOrDefault();

    private static bool integer(XElement dictionary, string key, out uint result)
    {
        XElement? value = field(dictionary, key);
        return uint.TryParse(value?.Name == "integer" ? value.Value : null, NumberStyles.None,
            CultureInfo.InvariantCulture, out result);
    }
}
