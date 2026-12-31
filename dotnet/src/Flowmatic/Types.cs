namespace Flowmatic;

internal static class ParamCopy
{
    public static Dictionary<string, object?> Copy(IReadOnlyDictionary<string, object?>? source)
    {
        var copy = new Dictionary<string, object?>();
        if (source is null)
        {
            return copy;
        }

        foreach (var pair in source)
        {
            copy[pair.Key] = pair.Value;
        }

        return copy;
    }
}
