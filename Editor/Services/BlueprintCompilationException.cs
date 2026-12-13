using System;

namespace Ludork.Services;

internal sealed class BlueprintCompilationException(string message) : Exception(message);
