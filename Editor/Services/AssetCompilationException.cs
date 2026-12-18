using System;

namespace Ludork.Services;

internal sealed class AssetCompilationException(string message) : Exception(message);
