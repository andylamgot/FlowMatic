import asyncio
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent))
from pocketflow import (
    AsyncBatchNode,
    AsyncFlow,
    AsyncNode,
    AsyncParallelBatchFlow,
    AsyncParallelBatchNode,
    BatchFlow,
    Flow,
    Node,
)


class TestMaxRetriesValidation(unittest.TestCase):
    def test_zero_max_retries_rejected(self):
        with self.assertRaises(ValueError):
            Node(max_retries=0)

    def test_negative_max_retries_rejected(self):
        with self.assertRaises(ValueError):
            AsyncNode(max_retries=-1)

    def test_exec_still_runs_with_default_retries(self):
        class Ok(Node):
            def exec(self, prep_res):
                return "ran"

            def post(self, shared, prep_res, exec_res):
                shared["exec_res"] = exec_res

        shared = {}
        Ok().run(shared)
        self.assertEqual(shared["exec_res"], "ran")


class TestMissingStartNode(unittest.TestCase):
    def test_flow_without_start_raises(self):
        with self.assertRaises(ValueError):
            Flow().run({})

    def test_async_flow_without_start_raises(self):
        with self.assertRaises(ValueError):
            asyncio.run(AsyncFlow().run_async({}))

    def test_batch_flow_without_start_raises_when_it_has_work(self):
        class BF(BatchFlow):
            def prep(self, shared):
                return [{"k": 1}]

        with self.assertRaises(ValueError):
            BF().run({})


class TestAsyncBatchNonePrep(unittest.TestCase):
    def test_async_batch_node_none_prep_is_empty(self):
        class AB(AsyncBatchNode):
            async def exec_async(self, item):
                return item

            async def post_async(self, shared, prep_res, exec_res):
                shared["results"] = exec_res

        shared = {}
        asyncio.run(AB().run_async(shared))
        self.assertEqual(shared["results"], [])

    def test_async_parallel_batch_node_none_prep_is_empty(self):
        class AP(AsyncParallelBatchNode):
            async def exec_async(self, item):
                return item

            async def post_async(self, shared, prep_res, exec_res):
                shared["results"] = exec_res

        shared = {}
        asyncio.run(AP().run_async(shared))
        self.assertEqual(shared["results"], [])


class ParallelAlwaysFail(AsyncParallelBatchNode):
    """One item always fails while another stays in flight."""

    def __init__(self):
        super().__init__(max_retries=3)
        self.attempts, self.seen = [], []

    async def prep_async(self, shared):
        return ["bad", "late"]

    async def exec_async(self, item):
        if item == "late":
            await asyncio.sleep(0.05)
            return "ok"
        number = self.cur_retry
        self.attempts.append(number)
        if number == 2:
            await asyncio.sleep(0.01)
        self.seen.append(self.cur_retry)
        raise ValueError("bad")


class ParallelFlaky(AsyncParallelBatchNode):
    def __init__(self, plan):
        super().__init__(max_retries=3)
        self.plan, self.calls = plan, {k: [] for k in plan}

    async def prep_async(self, shared):
        return list(self.plan)

    async def exec_async(self, item):
        delay, succeeds = self.plan[item][len(self.calls[item])]
        number = self.cur_retry
        await asyncio.sleep(delay)
        self.calls[item].append((number, self.cur_retry))
        if not succeeds:
            raise ValueError(item)
        return item

    async def post_async(self, shared, prep_res, exec_res):
        shared["results"] = exec_res


class TestParallelRetryIsolation(unittest.TestCase):
    def test_always_failing_item_raises_after_own_retries(self):
        node = ParallelAlwaysFail()
        with self.assertRaises(ValueError):
            asyncio.run(node.run_async({}))
        self.assertEqual(node.attempts, [0, 1, 2])
        self.assertEqual(node.seen, [0, 1, 2])

    def test_items_retry_independently(self):
        node = ParallelFlaky(
            {
                "A": [(0.05, False), (0, True)],
                "B": [(0.01, False), (0.01, False), (0.2, True)],
            }
        )
        shared = {}
        asyncio.run(node.run_async(shared))
        self.assertEqual(shared["results"], ["A", "B"])
        self.assertEqual(node.calls, {"A": [(0, 0), (1, 1)], "B": [(0, 0), (1, 1), (2, 2)]})


class TestParamsIsolation(unittest.TestCase):
    def test_set_params_copies_input_dict(self):
        node = Node()
        params = {"k": "v"}
        node.set_params(params)
        params["k"] = "mutated"
        self.assertEqual(node.params["k"], "v")

    def test_node_param_mutation_does_not_leak_to_later_nodes(self):
        class Mutator(Node):
            def prep(self, shared):
                self.params["seen"] = "mutator"

        class Reader(Node):
            def prep(self, shared):
                shared["later"] = dict(self.params)

        start = Mutator()
        reader = Reader()
        start >> reader
        flow = Flow(start=start)
        flow.set_params({"id": 1})
        shared = {}
        flow.run(shared)
        self.assertEqual(shared["later"], {"id": 1})
        self.assertEqual(flow.params, {"id": 1})

    def test_flow_reuse_does_not_keep_previous_run_params_on_nodes(self):
        class Capture(Node):
            def prep(self, shared):
                shared.setdefault("runs", []).append(dict(self.params))

        node = Capture()
        flow = Flow(start=node)
        flow.set_params({"run": 1})
        shared = {}
        flow.run(shared)
        flow.set_params({"run": 2})
        flow.run(shared)
        self.assertEqual(shared["runs"], [{"run": 1}, {"run": 2}])
        self.assertEqual(node.params, {})


class TestSharedStoreIsolation(unittest.TestCase):
    def test_separate_shared_dicts_do_not_leak_across_runs(self):
        class Write(Node):
            def prep(self, shared):
                shared["tenant"] = self.params["tenant"]

        node = Write()
        flow = Flow(start=node)
        a, b = {}, {}
        flow.set_params({"tenant": "a"})
        flow.run(a)
        flow.set_params({"tenant": "b"})
        flow.run(b)
        self.assertEqual(a, {"tenant": "a"})
        self.assertEqual(b, {"tenant": "b"})


class TestUnknownActionEndsFlow(unittest.TestCase):
    def test_unknown_action_does_not_follow_default_edge(self):
        class Start(Node):
            def post(self, shared, prep_res, exec_res):
                return "nope"

        class After(Node):
            def prep(self, shared):
                shared["after"] = True

        start, after = Start(), After()
        start >> after
        shared = {}
        last = Flow(start=start).run(shared)
        self.assertEqual(last, "nope")
        self.assertNotIn("after", shared)


class TestAsyncParallelBatchFlowEmpty(unittest.TestCase):
    def test_none_prep_is_noop(self):
        class PF(AsyncParallelBatchFlow):
            async def prep_async(self, shared):
                return None

        shared = {"ok": True}
        asyncio.run(PF(start=Node()).run_async(shared))
        self.assertEqual(shared, {"ok": True})


if __name__ == "__main__":
    unittest.main()
