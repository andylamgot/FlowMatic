using Xunit;

namespace Flowmatic.Tests;

public class ExamplesTest
{
    [Fact]
    public void HelloExampleWritesMessage()
    {
        Assert.Equal("hello from Flowmatic", HelloExample.Run()["message"]);
    }

    [Fact]
    public void BranchingRetriesUntilPass()
    {
        var shared = BranchingExample.Run(40);
        Assert.Equal("pass", shared["result"]);
        Assert.Equal(2, shared["attempts"]);
        Assert.Equal(70, shared["score"]);
    }

    [Fact]
    public void MapReduceSumsValues()
    {
        Assert.Equal(Enumerable.Range(0, 100).Sum(), MapReduceExample.Run(Enumerable.Range(0, 100).ToList()));
    }

    [Fact]
    public async Task JsonWorkflowFallsBackToLocalModel()
    {
        var shared = await JsonWorkflowExample.RunAsync(forceFail: true);
        Assert.Equal("local:ping", shared["answer"]);
    }

    [Fact]
    public async Task JsonWorkflowUsesCloudModelOnSuccess()
    {
        var shared = await JsonWorkflowExample.RunAsync(forceFail: false);
        Assert.Equal("cloud:gpt-4o:ping", shared["answer"]);
    }
}
