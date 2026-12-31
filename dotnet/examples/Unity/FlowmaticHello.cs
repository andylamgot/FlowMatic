using System.Collections.Generic;
using Flowmatic;
using UnityEngine;

public sealed class FlowmaticHello : MonoBehaviour
{
    private void Start()
    {
        var shared = new Dictionary<string, object?>();
        new Flow(new HelloNode()).Run(shared);
        Debug.Log(shared["message"]);
    }

    private sealed class HelloNode : Node
    {
        public override object? Prep(Dictionary<string, object?> shared)
        {
            shared["message"] = "hello from Flowmatic";
            return shared["message"];
        }
    }
}
