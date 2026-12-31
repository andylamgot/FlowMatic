using System.Collections;
using System.Text.Json;

namespace Flowmatic.Workflow;

public static class JsonValues
{
    public static object? JsonElementToAny(JsonElement? element)
    {
        if (element is null)
        {
            return null;
        }

        return JsonElementToAny(element.Value);
    }

    public static object? JsonElementToAny(JsonElement element) => element.ValueKind switch
    {
        JsonValueKind.Null or JsonValueKind.Undefined => null,
        JsonValueKind.String => element.GetString(),
        JsonValueKind.True => true,
        JsonValueKind.False => false,
        JsonValueKind.Number => NumberToAny(element),
        JsonValueKind.Array => element.EnumerateArray().Select(JsonElementToAny).ToList(),
        JsonValueKind.Object => element.EnumerateObject()
            .ToDictionary(p => p.Name, p => JsonElementToAny(p.Value)),
        _ => element.GetRawText(),
    };

    public static Dictionary<string, object?> JsonObjectToShared(JsonElement obj)
    {
        if (obj.ValueKind != JsonValueKind.Object)
        {
            throw new ArgumentException("Expected a JSON object", nameof(obj));
        }

        var shared = new Dictionary<string, object?>();
        foreach (var property in obj.EnumerateObject())
        {
            shared[property.Name] = JsonElementToAny(property.Value);
        }

        return shared;
    }

    public static JsonElement AnyToJsonElement(object? value)
    {
        var json = JsonSerializer.SerializeToElement(ToSerializable(value));
        return json;
    }

    public static Dictionary<string, JsonElement> SharedToJsonObject(IReadOnlyDictionary<string, object?> shared)
    {
        var result = new Dictionary<string, JsonElement>();
        foreach (var pair in shared)
        {
            result[pair.Key] = AnyToJsonElement(pair.Value);
        }

        return result;
    }

    public static string SharedToJson(IReadOnlyDictionary<string, object?> shared) =>
        JsonSerializer.Serialize(shared.ToDictionary(p => p.Key, p => ToSerializable(p.Value)));

    internal static bool TryGetIntegralNumber(JsonElement element, out long value)
    {
        value = 0;
        if (element.ValueKind != JsonValueKind.Number)
        {
            return false;
        }

        if (element.TryGetInt64(out value))
        {
            return true;
        }

        var raw = element.GetRawText();
        if (raw.IndexOf('.') >= 0)
        {
            return false;
        }

        if (!element.TryGetDouble(out var number) || double.IsNaN(number) || double.IsInfinity(number))
        {
            return false;
        }

        if (number < long.MinValue || number > long.MaxValue || number != Math.Truncate(number))
        {
            return false;
        }

        value = (long)number;
        return true;
    }

    private static object? NumberToAny(JsonElement element)
    {
        if (TryGetIntegralNumber(element, out var longValue))
        {
            return longValue;
        }

        return element.GetDouble();
    }

    private static object? ToSerializable(object? value) => value switch
    {
        null => null,
        JsonElement element => JsonElementToAny(element),
        string or bool or int or long or float or double or decimal => value,
        IDictionary dictionary => DictionaryToSerializable(dictionary),
        IEnumerable enumerable when value is not string => enumerable.Cast<object?>().Select(ToSerializable).ToList(),
        _ => value.ToString(),
    };

    private static Dictionary<string, object?> DictionaryToSerializable(IDictionary dictionary)
    {
        var map = new Dictionary<string, object?>();
        foreach (DictionaryEntry entry in dictionary)
        {
            map[entry.Key?.ToString() ?? ""] = ToSerializable(entry.Value);
        }

        return map;
    }
}
