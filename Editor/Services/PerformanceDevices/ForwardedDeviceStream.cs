using System;
using System.Net.Sockets;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class ForwardedDeviceStream(Socket socket, Func<Task> remove) : NetworkStream(socket, true)
{
    protected override void Dispose(bool disposing)
    {
        base.Dispose(disposing);
        if (disposing)
            remove().GetAwaiter().GetResult();
    }

    public override ValueTask DisposeAsync()
    {
        base.Dispose(true);
        GC.SuppressFinalize(this);
        return new(remove());
    }
}
