using System.Collections;
using Flowmatic.Runtime;

namespace Flowmatic;

public class BatchNode : Node
{
    public BatchNode(int maxRetries = 1, TimeSpan? wait = null)
        : base(maxRetries, wait)
    {
    }

    internal override object? ExecInternal(object? prepRes)
    {
        var items = BatchHelpers.AsItemList(prepRes);
        var results = new List<object?>(items.Count);
        foreach (var item in items)
        {
            results.Add(Runtime.Runtime.WithFreshRetry(() => base.ExecInternal(item)));
        }

        return results;
    }
}

public class BatchFlow : Flow
{
    public BatchFlow(BaseNode? start = null, RunLimits? limits = null)
        : base(start, limits)
    {
    }

    internal override string? RunInternal(Dictionary<string, object?> shared)
    {
        var prepRes = Prep(shared);
        var batches = BatchHelpers.AsParamBatches(prepRes);
        foreach (var batchParams in batches)
        {
            var merged = ParamCopy.Copy(Params);
            foreach (var pair in batchParams)
            {
                merged[pair.Key] = pair.Value;
            }

            Orchestrate(shared, merged);
        }

        return Post(shared, prepRes, null);
    }
}

internal static class BatchHelpers
{
    public static List<object?> AsItemList(object? prepRes)
    {
        switch (prepRes)
        {
            case null:
                return new List<object?>();
            case string:
                return new List<object?> { prepRes };
            case IDictionary:
                return new List<object?> { prepRes };
            case IEnumerable enumerable:
            {
                var items = new List<object?>();
                foreach (var item in enumerable)
                {
                    items.Add(item);
                }

                return items;
            }
            default:
                return new List<object?> { prepRes };
        }
    }

    public static List<Dictionary<string, object?>> AsParamBatches(object? prepRes)
    {
        if (prepRes is null)
        {
            return new List<Dictionary<string, object?>>();
        }

        var items = AsItemList(prepRes);
        var batches = new List<Dictionary<string, object?>>(items.Count);
        foreach (var item in items)
        {
            switch (item)
            {
                case null:
                    batches.Add(new Dictionary<string, object?>());
                    break;
                case IDictionary dictionary:
                {
                    var map = new Dictionary<string, object?>();
                    foreach (DictionaryEntry entry in dictionary)
                    {
                        map[entry.Key?.ToString() ?? ""] = entry.Value;
                    }

                    batches.Add(map);
                    break;
                }
                case IReadOnlyDictionary<string, object?> readOnly:
                    batches.Add(ParamCopy.Copy(readOnly));
                    break;
                default:
                    throw new FlowConfigurationException(
                        $"BatchFlow prep must return a list of param maps, got {item.GetType().Name}");
            }
        }

        return batches;
    }
}
