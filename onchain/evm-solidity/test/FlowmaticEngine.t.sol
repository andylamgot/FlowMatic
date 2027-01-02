// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {Test} from "forge-std/Test.sol";
import {FlowmaticEngine} from "../src/FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../src/FlowmaticTypes.sol";
import {MockERC20} from "../src/mocks/MockERC20.sol";
import {ReentrantReceiver} from "../src/mocks/ReentrantReceiver.sol";
import {ViewReadingReceiver} from "../src/mocks/ViewReadingReceiver.sol";
import {ReentrantERC20} from "../src/mocks/ReentrantERC20.sol";
import {StoreAdapter} from "../src/nodes/StoreAdapter.sol";
import {ReenteringAdapter} from "../src/nodes/ReenteringAdapter.sol";

contract FlowmaticEngineTest is Test {
    FlowmaticEngine internal engine;
    address internal owner = address(0xA11CE);
    address internal alice = address(0xB0B);
    address internal bob = address(0xB0B2);
    address internal carol = address(0xCA701);

    function setUp() public {
        engine = new FlowmaticEngine();
        vm.deal(owner, 100 ether);
        vm.deal(alice, 100 ether);
        vm.deal(address(engine), 50 ether);
    }

    function test_linearNopCompletes() public {
        uint256 wf = _registerLinear();
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        T.Run memory run = engine.getRun(runId);
        assertEq(run.status, T.ST_DONE);
        assertEq(run.steps, 2);
        assertEq(run.lastAction, T.ACT_SUCCESS);
    }

    function test_nullTargetEndsRun() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef({source: 1, action: T.ACT_SUCCESS, target: 0});
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }

    function test_branchingCheckGe() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](3);
        nodes[0] = _store(0, 5);
        nodes[1] = _checkGe(0, 10);
        nodes[2] = _store(1, 99);
        T.EdgeDef[] memory edges = new T.EdgeDef[](4);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 3);
        edges[2] = T.EdgeDef(2, T.ACT_FAIL, 0);
        edges[3] = T.EdgeDef(3, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(engine.getShared(runId, 1), 0);
    }

    function test_approvalThresholdAndPayout() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](3);
        nodes[0] = _checkValue(1 ether);
        nodes[1] = _approve(2, _addrs(alice, bob, carol));
        nodes[2] = _transferNative(payable(address(0)), 0.25 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](5);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(1, T.ACT_FAIL, 0);
        edges[2] = T.EdgeDef(2, T.ACT_APPROVED, 3);
        edges[3] = T.EdgeDef(2, T.ACT_REJECTED, 0);
        edges[4] = T.EdgeDef(3, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);

        uint256 before = alice.balance;
        vm.prank(alice);
        uint256 runId = engine.startRun{value: 1 ether}(wf);
        assertEq(engine.getRun(runId).status, T.ST_WAITING);

        vm.prank(alice);
        engine.approve(runId);
        assertEq(engine.getRun(runId).status, T.ST_WAITING);

        vm.prank(bob);
        engine.approve(runId);
        T.Run memory run = engine.getRun(runId);
        assertEq(run.status, T.ST_DONE);
        assertEq(alice.balance, before);
        assertEq(run.escrow, 0);
    }

    function test_rejectEndsFailed() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _approve(1, _addrs(alice, bob, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 0);
        edges[1] = T.EdgeDef(1, T.ACT_REJECTED, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(bob);
        engine.reject(runId);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
    }

    function test_agentCallbackWritesShared() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _agent(carol);
        nodes[1] = _checkGe(3, 42);
        T.EdgeDef[] memory edges = new T.EdgeDef[](3);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        edges[2] = T.EdgeDef(2, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_WAITING);

        vm.prank(carol);
        engine.fulfill(runId, T.ACT_SUCCESS, 3, 42);
        assertEq(engine.getShared(runId, 3), 42);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }

    function test_erc20Transfer() public {
        MockERC20 token = new MockERC20();
        token.mint(owner, 1_000 ether);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferErc20(address(token), alice, 10 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);
        _deposit(wf, address(token), 10 ether);
        vm.prank(alice);
        engine.startRun(wf);
        assertEq(token.balanceOf(alice), 10 ether);
    }

    function test_silentErc20StillSucceeds() public {
        MockERC20 token = new MockERC20();
        token.setSilent(true);
        token.mint(owner, 5 ether);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferErc20(address(token), alice, 1 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        _deposit(wf, address(token), 1 ether);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
        assertEq(token.balanceOf(alice), 1 ether);
    }

    function test_adapterWritesSlot() public {
        StoreAdapter adapter = new StoreAdapter(4, 77, T.ACT_SUCCESS);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _adapter(address(adapter));
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getShared(runId, 4), 77);
    }

    function test_cycleStopsAtMaxSteps() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 1);
        uint256 wf = _register(nodes, edges, 1, 3, 8, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        T.Run memory run = engine.getRun(runId);
        assertEq(run.status, T.ST_MAX_STEPS);
        assertEq(run.steps, 3);
    }

    function test_stepBudgetRequiresFollowUp() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](3);
        nodes[0] = _nop();
        nodes[1] = _nop();
        nodes[2] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](3);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 3);
        edges[2] = T.EdgeDef(3, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 1, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_RUNNING);
        engine.step(runId);
        engine.step(runId);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
        assertEq(engine.getRun(runId).steps, 3);
    }

    function test_runsAreIsolated() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _store(0, 11);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(alice);
        uint256 a = engine.startRun(wf);
        vm.prank(bob);
        uint256 b = engine.startRun(wf);
        assertEq(engine.getShared(a, 0), 11);
        assertEq(engine.getShared(b, 0), 11);
        assertTrue(a != b);
        assertEq(engine.getRun(a).starter, alice);
        assertEq(engine.getRun(b).starter, bob);
    }

    function test_ownerOnlyLockAndStart() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](0);
        vm.prank(owner);
        uint256 wf = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(alice);
        vm.expectRevert(FlowmaticEngine.NotWorkflowOwner.selector);
        engine.lockWorkflow(wf);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.WorkflowNotLocked.selector);
        engine.startRun(wf);
        vm.prank(owner);
        engine.lockWorkflow(wf);
        vm.prank(alice);
        vm.expectRevert(FlowmaticEngine.StartDenied.selector);
        engine.startRun(wf);
    }

    function test_strangerCannotApprove() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _approve(1, _addrs(alice, bob, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.NotApprover.selector);
        engine.approve(runId);
    }

    function test_reentrantNativeTransferBlocked() public {
        ReentrantReceiver receiver = new ReentrantReceiver();
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferNative(payable(address(receiver)), 1 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        edges[1] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        receiver.arm(engine, 1);
        uint256 before = address(engine).balance;
        vm.prank(alice);
        uint256 runId = engine.startRun{value: 1 ether}(wf);
        assertEq(runId, 1);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(address(engine).balance, before);
        assertEq(address(receiver).balance, 0);
    }

    function test_reentrantAdapterBlocked() public {
        ReenteringAdapter adapter = new ReenteringAdapter(engine);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _adapter(address(adapter));
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        edges[1] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(engine.getRun(runId).steps, 1);
    }

    function test_reentrantErc20Blocked() public {
        ReentrantERC20 token = new ReentrantERC20();
        token.mint(owner, 5 ether);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferErc20(address(token), alice, 1 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        edges[1] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.startPrank(owner);
        token.approve(address(engine), 1 ether);
        engine.depositToken(wf, address(token), 1 ether);
        vm.stopPrank();
        token.arm(engine, 1);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        assertEq(token.balanceOf(alice), 0);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
    }

    function test_timeoutExpire() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _approve(1, _addrs(alice, bob, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 10, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.warp(block.timestamp + 11);
        engine.expire(runId);
        assertEq(engine.getRun(runId).status, T.ST_TIMEOUT);
    }

    function test_strangerCannotFulfill() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _agent(owner);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(alice);
        vm.expectRevert(FlowmaticEngine.NotFulfiller.selector);
        engine.fulfill(runId, T.ACT_SUCCESS, 0, 1);
    }

    function test_doubleApproveRejected() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _approve(2, _addrs(alice, bob, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(alice);
        engine.approve(runId);
        vm.prank(alice);
        vm.expectRevert(FlowmaticEngine.AlreadyApproved.selector);
        engine.approve(runId);
    }

    function test_secondApproveNodeAcceptsSameApprover() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _approve(1, _addrs(alice, bob, carol));
        nodes[1] = _approve(1, _addrs(alice, bob, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 2);
        edges[1] = T.EdgeDef(2, T.ACT_APPROVED, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(alice);
        engine.approve(runId);
        assertEq(engine.getRun(runId).status, T.ST_WAITING);
        assertEq(engine.getRun(runId).currentNode, 2);
        vm.prank(alice);
        engine.approve(runId);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }

    function test_approvalLoopClearsPriorVote() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _approve(1, _addrs(alice, bob, carol));
        nodes[1] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_APPROVED, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 1);
        uint256 wf = _register(nodes, edges, 1, 4, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(alice);
        engine.approve(runId);
        assertEq(engine.getRun(runId).status, T.ST_WAITING);
        vm.prank(alice);
        engine.approve(runId);
        assertEq(engine.getRun(runId).status, T.ST_MAX_STEPS);
    }

    function test_retriesCountTowardMaxSteps() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferNative(alice, 100 ether);
        nodes[0].maxRetries = 255;
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 3, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        T.Run memory run = engine.getRun(runId);
        assertEq(run.status, T.ST_MAX_STEPS);
        assertEq(run.steps, 3);
    }

    function test_duplicateApproverRejected() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _approve(1, _addrs(alice, alice, carol));
        T.EdgeDef[] memory edges = new T.EdgeDef[](0);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.InvalidGraph.selector);
        engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
    }

    function test_fulfillRejectsOutOfRangeSlot() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _agent(carol);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        vm.prank(carol);
        vm.expectRevert(FlowmaticEngine.InvalidGraph.selector);
        engine.fulfill(runId, T.ACT_SUCCESS, 16, 1);
    }

    function test_failDoesNotFollowDefaultEdge() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _checkGe(0, 10);
        nodes[1] = _store(1, 777);
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_DEFAULT, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getShared(runId, 1), 0);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(engine.getRun(runId).lastAction, T.ACT_FAIL);
    }

    function test_duplicateEdgeRejected() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _nop();
        nodes[1] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.InvalidGraph.selector);
        engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
    }

    function test_retryEdgeIsTaken() public {
        StoreAdapter adapter = new StoreAdapter(0, 1, T.ACT_RETRY);
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _adapter(address(adapter));
        nodes[1] = _store(1, 99);
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_RETRY, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getShared(runId, 1), 99);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }

    function test_adapterRejectedEndsFailed() public {
        StoreAdapter adapter = new StoreAdapter(0, 0, T.ACT_REJECTED);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _adapter(address(adapter));
        T.EdgeDef[] memory edges = new T.EdgeDef[](0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).lastAction, T.ACT_REJECTED);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
    }

    function test_publicStartCannotSpendAnotherRunsEscrow() public {
        T.NodeDef[] memory payNodes = new T.NodeDef[](2);
        payNodes[0] = _approve(1, _addrs(alice, bob, carol));
        payNodes[1] = _transferNative(address(0), 0.25 ether);
        T.EdgeDef[] memory payEdges = new T.EdgeDef[](3);
        payEdges[0] = T.EdgeDef(1, T.ACT_APPROVED, 2);
        payEdges[1] = T.EdgeDef(1, T.ACT_REJECTED, 0);
        payEdges[2] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        uint256 payWf = _register(payNodes, payEdges, 1, 8, 8, 1 days, true);
        vm.prank(alice);
        uint256 payRun = engine.startRun{value: 1 ether}(payWf);

        T.NodeDef[] memory drainNodes = new T.NodeDef[](1);
        drainNodes[0] = _transferNative(address(0), 1 ether);
        T.EdgeDef[] memory drainEdges = new T.EdgeDef[](1);
        drainEdges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        uint256 drainWf = _register(drainNodes, drainEdges, 1, 4, 4, 1 days, true);
        uint256 attackerBefore = bob.balance;
        vm.prank(bob);
        uint256 drainRun = engine.startRun(drainWf);
        assertEq(engine.getRun(drainRun).status, T.ST_FAILED);
        assertEq(bob.balance, attackerBefore);

        uint256 aliceBefore = alice.balance;
        vm.prank(alice);
        engine.approve(payRun);
        assertEq(engine.getRun(payRun).status, T.ST_DONE);
        assertEq(alice.balance, aliceBefore + 1 ether);
    }

    function test_failedRunRefundsPaidEth() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _checkValue(2 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        uint256 before = alice.balance;
        vm.prank(alice);
        uint256 runId = engine.startRun{value: 1 ether}(wf);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(alice.balance, before);
        assertEq(engine.getRun(runId).escrow, 0);
    }

    function test_graphHashIncludesPublicStart() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](0);
        vm.prank(owner);
        uint256 a = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        uint256 b = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, true);
        assertTrue(engine.getWorkflow(a).graphHash != engine.getWorkflow(b).graphHash);
    }

    function test_payoutAllowsRecipientView() public {
        ViewReadingReceiver receiver = new ViewReadingReceiver();
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferNative(address(receiver), 1 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        edges[1] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 4, 4, 1 days, true);
        receiver.arm(engine, 1);
        vm.prank(alice);
        uint256 runId = engine.startRun{value: 1 ether}(wf);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
        assertEq(address(receiver).balance, 1 ether);
        assertTrue(receiver.sawRun());
    }

    function test_invalidGraphRejected() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 9);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.InvalidGraph.selector);
        engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
    }

    function test_transferRetriesThenFails() public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _transferNative(alice, 100 ether);
        nodes[0].maxRetries = 2;
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 wf = _register(nodes, edges, 1, 8, 8, 1 days, true);
        vm.prank(alice);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
    }

    function _registerLinear() internal returns (uint256) {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _nop();
        nodes[1] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        return _register(nodes, edges, 1, 8, 8, 1 days, false);
    }

    function test_publicWorkflowCannotDrainOtherWorkflowTokens() public {
        MockERC20 token = new MockERC20();
        token.mint(owner, 9 ether);
        T.NodeDef[] memory funded = new T.NodeDef[](1);
        funded[0] = _nop();
        T.EdgeDef[] memory noEdges = new T.EdgeDef[](0);
        uint256 fundedWf = _register(funded, noEdges, 1, 4, 4, 1 days, false);
        _deposit(fundedWf, address(token), 9 ether);

        T.NodeDef[] memory drain = new T.NodeDef[](1);
        drain[0] = _transferErc20(address(token), bob, 9 ether);
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_FAIL, 0);
        uint256 drainWf = _register(drain, edges, 1, 4, 4, 1 days, true);
        vm.prank(bob);
        uint256 runId = engine.startRun(drainWf);
        assertEq(engine.getRun(runId).status, T.ST_FAILED);
        assertEq(token.balanceOf(bob), 0);
        assertEq(engine.getTokenInventory(fundedWf, address(token)), 9 ether);
        assertEq(token.balanceOf(address(engine)), 9 ether);
    }

    function _deposit(uint256 workflowId, address token, uint256 amount) internal {
        vm.startPrank(owner);
        MockERC20(token).approve(address(engine), amount);
        engine.depositToken(workflowId, token, amount);
        vm.stopPrank();
    }

    function _register(
        T.NodeDef[] memory nodes,
        T.EdgeDef[] memory edges,
        uint16 startNode,
        uint32 maxSteps,
        uint16 maxStepsPerTx,
        uint64 timeoutSeconds,
        bool publicStart
    ) internal returns (uint256 wf) {
        vm.prank(owner);
        wf = engine.registerWorkflow(nodes, edges, startNode, maxSteps, maxStepsPerTx, timeoutSeconds, publicStart);
        vm.prank(owner);
        engine.lockWorkflow(wf);
    }

    function _nop() internal pure returns (T.NodeDef memory n) {
        n.nodeType = T.TYPE_NOP;
        n.maxRetries = 1;
        n.approvers = new address[](0);
    }

    function _store(uint8 slot, uint256 value) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_STORE;
        n.slot = slot;
        n.amount = value;
    }

    function _checkGe(uint8 slot, uint256 minValue) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_CHECK_GE;
        n.slot = slot;
        n.minValue = minValue;
    }

    function _checkValue(uint256 minValue) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_CHECK_VALUE;
        n.minValue = minValue;
    }

    function _approve(uint8 threshold, address[] memory approvers) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_APPROVE;
        n.threshold = threshold;
        n.approvers = approvers;
    }

    function _agent(address fulfiller) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_AGENT;
        n.account = fulfiller;
    }

    function _transferNative(address to, uint256 amount) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_TRANSFER_NATIVE;
        n.account = to;
        n.amount = amount;
    }

    function _transferErc20(address token, address to, uint256 amount) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_TRANSFER_ERC20;
        n.token = token;
        n.account = to;
        n.amount = amount;
    }

    function _adapter(address adapter) internal pure returns (T.NodeDef memory n) {
        n = _nop();
        n.nodeType = T.TYPE_ADAPTER;
        n.adapter = adapter;
    }

    function _addrs(address a, address b, address c) internal pure returns (address[] memory xs) {
        xs = new address[](3);
        xs[0] = a;
        xs[1] = b;
        xs[2] = c;
    }
}
