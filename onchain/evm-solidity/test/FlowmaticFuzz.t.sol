// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {Test} from "forge-std/Test.sol";
import {FlowmaticEngine} from "../src/FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../src/FlowmaticTypes.sol";

contract FlowmaticFuzzTest is Test {
    FlowmaticEngine internal engine;
    address internal owner = address(0xA11CE);

    function setUp() public {
        engine = new FlowmaticEngine();
    }

    function testFuzz_cycleNeverExceedsMaxSteps(uint8 maxSteps) public {
        maxSteps = uint8(bound(maxSteps, 1, 24));
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 1);
        vm.prank(owner);
        uint256 wf = engine.registerWorkflow(nodes, edges, 1, maxSteps, 32, 1 days, false);
        vm.prank(owner);
        engine.lockWorkflow(wf);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        T.Run memory run = engine.getRun(runId);
        assertLe(run.steps, maxSteps);
        assertEq(run.status, T.ST_MAX_STEPS);
        assertEq(run.steps, maxSteps);
    }

    function testFuzz_storeRoundTrip(uint8 slot, uint256 value) public {
        slot = uint8(bound(slot, 0, 15));
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        nodes[0].nodeType = T.TYPE_STORE;
        nodes[0].slot = slot;
        nodes[0].amount = value;
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        vm.prank(owner);
        uint256 wf = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        engine.lockWorkflow(wf);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        assertEq(engine.getShared(runId, slot), value);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }

    function testFuzz_checkGe(uint256 stored, uint256 minValue) public {
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _nop();
        nodes[0].nodeType = T.TYPE_STORE;
        nodes[0].amount = stored;
        nodes[1] = _nop();
        nodes[1].nodeType = T.TYPE_CHECK_GE;
        nodes[1].minValue = minValue;
        T.EdgeDef[] memory edges = new T.EdgeDef[](3);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 0);
        edges[2] = T.EdgeDef(2, T.ACT_FAIL, 0);
        vm.prank(owner);
        uint256 wf = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, false);
        vm.prank(owner);
        engine.lockWorkflow(wf);
        vm.prank(owner);
        uint256 runId = engine.startRun(wf);
        uint8 expected = stored >= minValue ? T.ST_DONE : T.ST_FAILED;
        assertEq(engine.getRun(runId).status, expected);
    }

    function testFuzz_isolatedRuns(uint256 a, uint256 b) public {
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        nodes[0].nodeType = T.TYPE_STORE;
        nodes[0].amount = a;
        T.EdgeDef[] memory edges = new T.EdgeDef[](1);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 0);
        vm.prank(owner);
        uint256 wf = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(owner);
        engine.lockWorkflow(wf);

        vm.prank(owner);
        uint256 runA = engine.startRun(wf);

        nodes[0].amount = b;
        vm.prank(owner);
        uint256 wf2 = engine.registerWorkflow(nodes, edges, 1, 4, 4, 1 days, true);
        vm.prank(owner);
        engine.lockWorkflow(wf2);
        vm.prank(address(0xB0B));
        uint256 runB = engine.startRun(wf2);

        assertEq(engine.getShared(runA, 0), a);
        assertEq(engine.getShared(runB, 0), b);
    }

    function testFuzz_invalidStartRejected(uint16 startNode) public {
        vm.assume(startNode == 0 || startNode > 1);
        T.NodeDef[] memory nodes = new T.NodeDef[](1);
        nodes[0] = _nop();
        T.EdgeDef[] memory edges = new T.EdgeDef[](0);
        vm.prank(owner);
        vm.expectRevert(FlowmaticEngine.InvalidGraph.selector);
        engine.registerWorkflow(nodes, edges, startNode, 4, 4, 1 days, false);
    }

    function _nop() internal pure returns (T.NodeDef memory n) {
        n.nodeType = T.TYPE_NOP;
        n.maxRetries = 1;
        n.approvers = new address[](0);
    }
}
