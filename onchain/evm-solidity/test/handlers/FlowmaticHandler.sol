// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {FlowmaticEngine} from "../../src/FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../../src/FlowmaticTypes.sol";

contract FlowmaticHandler {
    FlowmaticEngine public engine;
    address public owner;
    uint256 public workflowId;
    uint256[] public runIds;
    mapping(uint256 => bool) public wasTerminal;

    constructor(FlowmaticEngine engine_) {
        engine = engine_;
        owner = address(this);
        T.NodeDef[] memory nodes = new T.NodeDef[](2);
        nodes[0] = _nop();
        nodes[1] = _nop();
        nodes[1].nodeType = T.TYPE_STORE;
        nodes[1].amount = 1;
        T.EdgeDef[] memory edges = new T.EdgeDef[](2);
        edges[0] = T.EdgeDef(1, T.ACT_SUCCESS, 2);
        edges[1] = T.EdgeDef(2, T.ACT_SUCCESS, 1);
        workflowId = engine.registerWorkflow(nodes, edges, 1, 6, 2, 30 days, true);
        engine.lockWorkflow(workflowId);
    }

    function runCount() external view returns (uint256) {
        return runIds.length;
    }

    function start(uint96) external {
        try engine.startRun(workflowId) returns (uint256 runId) {
            runIds.push(runId);
            _mark(runId);
        } catch {}
    }

    function step(uint256 seed) external {
        if (runIds.length == 0) return;
        uint256 runId = runIds[seed % runIds.length];
        try engine.step(runId) {} catch {}
        _mark(runId);
    }

    function expire(uint256 seed) external {
        if (runIds.length == 0) return;
        uint256 runId = runIds[seed % runIds.length];
        try engine.expire(runId) {} catch {}
        _mark(runId);
    }

    function _mark(uint256 runId) private {
        uint8 status = engine.getRun(runId).status;
        if (status == T.ST_DONE || status == T.ST_FAILED || status == T.ST_MAX_STEPS || status == T.ST_TIMEOUT) {
            wasTerminal[runId] = true;
        }
    }

    function _nop() private pure returns (T.NodeDef memory n) {
        n.nodeType = T.TYPE_NOP;
        n.maxRetries = 1;
        n.approvers = new address[](0);
    }
}
