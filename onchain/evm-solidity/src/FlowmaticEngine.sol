// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {IFlowmaticNode} from "./IFlowmaticNode.sol";
import {FlowmaticTypes as T} from "./FlowmaticTypes.sol";

contract FlowmaticEngine {
    error NotWorkflowOwner();
    error ConfigFrozen();
    error WorkflowNotLocked();
    error WorkflowMissing();
    error RunMissing();
    error InvalidGraph();
    error StartDenied();
    error RunNotActive();
    error RunNotWaiting();
    error NotApprover();
    error AlreadyApproved();
    error NotFulfiller();
    error Reentrant();
    error TransferFailed();
    error UnknownNodeType();
    error AdapterFailed();
    error NothingToClaim();
    error RefundFailed();

    event WorkflowRegistered(uint256 indexed workflowId, address indexed owner, bytes32 graphHash);
    event WorkflowLocked(uint256 indexed workflowId);
    event RunStarted(uint256 indexed runId, uint256 indexed workflowId, address indexed starter, uint256 paidValue);
    event NodeExecuted(uint256 indexed runId, uint16 indexed nodeIndex, uint8 action, uint32 steps, uint8 status);
    event RunWaiting(uint256 indexed runId, uint16 indexed nodeIndex, uint8 waitKind);
    event RunApproved(uint256 indexed runId, address indexed approver, uint8 approvalCount, uint8 threshold);
    event RunRejected(uint256 indexed runId, address indexed approver);
    event AgentRequested(uint256 indexed runId, uint16 indexed nodeIndex, address indexed fulfiller);
    event AgentFulfilled(uint256 indexed runId, address indexed fulfiller, uint8 action);
    event SharedWritten(uint256 indexed runId, uint8 indexed slot, uint256 value);
    event NativeTransferred(uint256 indexed runId, address indexed to, uint256 amount);
    event TokenTransferred(uint256 indexed runId, address indexed token, address indexed to, uint256 amount);
    event TokenDeposited(uint256 indexed workflowId, address indexed token, address indexed from, uint256 amount);
    event RunFinished(uint256 indexed runId, uint8 status, uint8 lastAction, uint32 steps);
    event EscrowRefunded(uint256 indexed runId, address indexed starter, uint256 amount);
    event EscrowClaimable(uint256 indexed runId, address indexed starter, uint256 amount);

    uint256 public nextWorkflowId = 1;
    uint256 public nextRunId = 1;

    mapping(uint256 => T.Workflow) private _workflows;
    mapping(uint256 => mapping(uint16 => T.Node)) private _nodes;
    mapping(uint256 => mapping(uint16 => address[])) private _approvers;
    mapping(uint256 => T.EdgeDef[]) private _edges;
    mapping(uint256 => T.Run) private _runs;
    mapping(uint256 => mapping(uint8 => uint256)) private _shared;
    mapping(uint256 => mapping(uint16 => mapping(address => bool))) private _approved;
    mapping(uint256 => mapping(address => uint256)) private _tokenInventory;

    uint256 private _locked = 1;

    modifier nonReentrant() {
        if (_locked != 1) revert Reentrant();
        _locked = 2;
        _;
        _locked = 1;
    }

    function registerWorkflow(
        T.NodeDef[] calldata nodes,
        T.EdgeDef[] calldata edges,
        uint16 startNode,
        uint32 maxSteps,
        uint16 maxStepsPerTx,
        uint64 timeoutSeconds,
        bool allowPublicStart
    ) external returns (uint256 workflowId) {
        uint16 n = uint16(nodes.length);
        uint16 e = uint16(edges.length);
        if (n == 0 || n > T.MAX_NODES || e > T.MAX_EDGES) revert InvalidGraph();
        if (startNode == 0 || startNode > n) revert InvalidGraph();
        if (maxSteps == 0 || maxStepsPerTx == 0 || timeoutSeconds == 0) revert InvalidGraph();

        workflowId = nextWorkflowId++;
        T.Workflow storage wf = _workflows[workflowId];
        wf.owner = msg.sender;
        wf.startNode = startNode;
        wf.nodeCount = n;
        wf.edgeCount = e;
        wf.maxSteps = maxSteps;
        wf.maxStepsPerTx = maxStepsPerTx;
        wf.timeoutSeconds = timeoutSeconds;
        wf.allowPublicStart = allowPublicStart;

        for (uint16 i = 0; i < n; i++) {
            _storeNode(workflowId, i + 1, nodes[i]);
        }
        for (uint16 j = 0; j < e; j++) {
            T.EdgeDef calldata edge = edges[j];
            if (edge.source == 0 || edge.source > n) revert InvalidGraph();
            if (edge.target > n) revert InvalidGraph();
            for (uint16 k = 0; k < j; k++) {
                if (edges[k].source == edge.source && edges[k].action == edge.action) revert InvalidGraph();
            }
            _edges[workflowId].push(edge);
        }

        wf.graphHash = keccak256(
            abi.encode(nodes, edges, startNode, maxSteps, maxStepsPerTx, timeoutSeconds, allowPublicStart)
        );
        emit WorkflowRegistered(workflowId, msg.sender, wf.graphHash);
    }

    function depositToken(uint256 workflowId, address token, uint256 amount) external nonReentrant {
        T.Workflow storage wf = _workflows[workflowId];
        if (wf.owner == address(0)) revert WorkflowMissing();
        if (token == address(0) || amount == 0) revert InvalidGraph();
        if (!_safeTransferFrom(token, msg.sender, address(this), amount)) revert TransferFailed();
        _tokenInventory[workflowId][token] += amount;
        emit TokenDeposited(workflowId, token, msg.sender, amount);
    }

    function lockWorkflow(uint256 workflowId) external {
        T.Workflow storage wf = _requireOwner(workflowId);
        wf.locked = true;
        emit WorkflowLocked(workflowId);
    }

    function startRun(uint256 workflowId) external payable nonReentrant returns (uint256 runId) {
        T.Workflow storage wf = _workflows[workflowId];
        if (wf.owner == address(0)) revert WorkflowMissing();
        if (!wf.locked) revert WorkflowNotLocked();
        if (!wf.allowPublicStart && msg.sender != wf.owner) revert StartDenied();

        runId = nextRunId++;
        T.Run storage run = _runs[runId];
        run.workflowId = workflowId;
        run.starter = msg.sender;
        run.currentNode = wf.startNode;
        run.status = T.ST_RUNNING;
        run.startedAt = uint64(block.timestamp);
        run.paidValue = msg.value;
        run.escrow = msg.value;

        emit RunStarted(runId, workflowId, msg.sender, msg.value);
        _advance(runId);
    }

    function step(uint256 runId) external nonReentrant {
        T.Run storage run = _requireRun(runId);
        if (run.status != T.ST_RUNNING) revert RunNotActive();
        _advance(runId);
    }

    function approve(uint256 runId) external nonReentrant {
        T.Run storage run = _requireWaiting(runId, T.WAIT_APPROVE);
        if (!_isApprover(run.workflowId, run.currentNode, msg.sender)) revert NotApprover();
        if (_approved[runId][run.currentNode][msg.sender]) revert AlreadyApproved();

        _approved[runId][run.currentNode][msg.sender] = true;
        run.approvalCount += 1;
        T.Node storage node = _nodes[run.workflowId][run.currentNode];
        emit RunApproved(runId, msg.sender, run.approvalCount, node.threshold);

        if (run.approvalCount >= node.threshold) {
            _resume(runId, T.ACT_APPROVED);
        }
    }

    function reject(uint256 runId) external nonReentrant {
        T.Run storage run = _requireWaiting(runId, T.WAIT_APPROVE);
        if (!_isApprover(run.workflowId, run.currentNode, msg.sender) && msg.sender != _workflows[run.workflowId].owner)
        {
            revert NotApprover();
        }
        emit RunRejected(runId, msg.sender);
        _resume(runId, T.ACT_REJECTED);
    }

    function expire(uint256 runId) external nonReentrant {
        T.Run storage run = _requireRun(runId);
        if (run.status != T.ST_RUNNING && run.status != T.ST_WAITING) revert RunNotActive();
        T.Workflow storage wf = _workflows[run.workflowId];
        if (block.timestamp <= uint256(run.startedAt) + uint256(wf.timeoutSeconds)) revert RunNotActive();
        _finish(runId, T.ST_TIMEOUT);
    }

    function fulfill(uint256 runId, uint8 action, uint8 slot, uint256 value) external nonReentrant {
        T.Run storage run = _requireWaiting(runId, T.WAIT_AGENT);
        T.Node storage node = _nodes[run.workflowId][run.currentNode];
        address fulfiller = node.account == address(0) ? _workflows[run.workflowId].owner : node.account;
        if (msg.sender != fulfiller) revert NotFulfiller();
        if (action == T.ACT_WAIT) revert InvalidGraph();
        if (slot >= T.SHARED_SLOTS) revert InvalidGraph();
        _shared[runId][slot] = value;
        emit SharedWritten(runId, slot, value);
        emit AgentFulfilled(runId, msg.sender, action);
        _resume(runId, action);
    }

    function claimRefund(uint256 runId) external nonReentrant {
        T.Run storage run = _requireRun(runId);
        if (run.status == T.ST_RUNNING || run.status == T.ST_WAITING || run.status == T.ST_NONE) {
            revert RunNotActive();
        }
        uint256 amount = run.escrow;
        if (amount == 0) revert NothingToClaim();
        run.escrow = 0;
        (bool ok,) = run.starter.call{value: amount}("");
        if (!ok) {
            run.escrow = amount;
            revert RefundFailed();
        }
        emit EscrowRefunded(runId, run.starter, amount);
    }

    function getWorkflow(uint256 workflowId) external view returns (T.Workflow memory) {
        return _workflows[workflowId];
    }

    function getNode(uint256 workflowId, uint16 nodeIndex) external view returns (T.Node memory) {
        return _nodes[workflowId][nodeIndex];
    }

    function getApprovers(uint256 workflowId, uint16 nodeIndex) external view returns (address[] memory) {
        return _approvers[workflowId][nodeIndex];
    }

    function getEdges(uint256 workflowId) external view returns (T.EdgeDef[] memory) {
        return _edges[workflowId];
    }

    function getRun(uint256 runId) external view returns (T.Run memory) {
        return _runs[runId];
    }

    function getShared(uint256 runId, uint8 slot) external view returns (uint256) {
        return _shared[runId][slot];
    }

    function getTokenInventory(uint256 workflowId, address token) external view returns (uint256) {
        return _tokenInventory[workflowId][token];
    }

    function _storeNode(uint256 workflowId, uint16 index, T.NodeDef calldata def) private {
        if (def.nodeType < T.TYPE_NOP || def.nodeType > T.TYPE_ADAPTER) revert UnknownNodeType();
        if (def.slot >= T.SHARED_SLOTS) revert InvalidGraph();
        if (def.nodeType == T.TYPE_ADAPTER && def.adapter == address(0)) revert InvalidGraph();
        if (def.nodeType == T.TYPE_APPROVE) {
            if (def.threshold == 0 || def.approvers.length < def.threshold) revert InvalidGraph();
            if (def.approvers.length > T.MAX_APPROVERS) revert InvalidGraph();
            for (uint256 i = 0; i < def.approvers.length; i++) {
                if (def.approvers[i] == address(0)) revert InvalidGraph();
                for (uint256 j = 0; j < i; j++) {
                    if (def.approvers[j] == def.approvers[i]) revert InvalidGraph();
                }
                _approvers[workflowId][index].push(def.approvers[i]);
            }
        }
        if (def.nodeType == T.TYPE_TRANSFER_ERC20 && def.token == address(0)) revert InvalidGraph();

        uint8 retries = def.maxRetries == 0 ? 1 : def.maxRetries;
        _nodes[workflowId][index] = T.Node({
            nodeType: def.nodeType,
            maxRetries: retries,
            slot: def.slot,
            threshold: def.threshold,
            adapter: def.adapter,
            token: def.token,
            account: def.account,
            amount: def.amount,
            minValue: def.minValue
        });
    }

    function _advance(uint256 runId) private {
        T.Run storage run = _runs[runId];
        T.Workflow storage wf = _workflows[run.workflowId];
        uint16 budget = wf.maxStepsPerTx;

        while (budget > 0 && run.status == T.ST_RUNNING) {
            if (block.timestamp > uint256(run.startedAt) + uint256(wf.timeoutSeconds)) {
                _finish(runId, T.ST_TIMEOUT);
                return;
            }
            if (run.steps >= wf.maxSteps) {
                _finish(runId, T.ST_MAX_STEPS);
                return;
            }

            run.steps += 1;
            budget -= 1;
            uint16 nodeIndex = run.currentNode;
            (uint8 action, bool paused) = _execNode(runId, nodeIndex);
            run.lastAction = action;
            emit NodeExecuted(runId, nodeIndex, action, run.steps, run.status);

            if (paused) {
                run.status = T.ST_WAITING;
                emit RunWaiting(runId, nodeIndex, run.waitKind);
                return;
            }
            if (action == T.ACT_RETRY) {
                (bool hasRetry, uint16 retryTarget) = _lookupSuccessor(run.workflowId, nodeIndex, T.ACT_RETRY);
                if (!hasRetry) continue;
                if (retryTarget == T.END_NODE) {
                    _finish(runId, T.ST_DONE);
                    return;
                }
                run.currentNode = retryTarget;
                run.retriesUsed = 0;
                continue;
            }

            uint16 next = _successor(run.workflowId, nodeIndex, action);
            if (next == T.END_NODE) {
                _finish(runId, _terminalStatus(action));
                return;
            }
            run.currentNode = next;
            run.retriesUsed = 0;
        }
    }

    function _resume(uint256 runId, uint8 action) private {
        T.Run storage run = _runs[runId];
        run.lastAction = action;
        run.waitKind = T.WAIT_NONE;
        run.status = T.ST_RUNNING;
        uint16 next = _successor(run.workflowId, run.currentNode, action);
        if (next == T.END_NODE) {
            _finish(runId, _terminalStatus(action));
            return;
        }
        run.currentNode = next;
        run.retriesUsed = 0;
        _advance(runId);
    }

    function _execNode(uint256 runId, uint16 nodeIndex) private returns (uint8 action, bool paused) {
        T.Run storage run = _runs[runId];
        T.Node storage node = _nodes[run.workflowId][nodeIndex];
        uint8 kind = node.nodeType;

        if (kind == T.TYPE_NOP) return (T.ACT_SUCCESS, false);
        if (kind == T.TYPE_STORE) {
            _shared[runId][node.slot] = node.amount;
            emit SharedWritten(runId, node.slot, node.amount);
            return (T.ACT_SUCCESS, false);
        }
        if (kind == T.TYPE_ADD) {
            uint256 next = _shared[runId][node.slot] + node.amount;
            _shared[runId][node.slot] = next;
            emit SharedWritten(runId, node.slot, next);
            return (T.ACT_SUCCESS, false);
        }
        if (kind == T.TYPE_CHECK_GE) {
            return (_shared[runId][node.slot] >= node.minValue ? T.ACT_SUCCESS : T.ACT_FAIL, false);
        }
        if (kind == T.TYPE_CHECK_VALUE) {
            return (run.paidValue >= node.minValue ? T.ACT_SUCCESS : T.ACT_FAIL, false);
        }
        if (kind == T.TYPE_CHECK_SENDER) {
            address expected = node.account == address(0) ? _workflows[run.workflowId].owner : node.account;
            return (run.starter == expected ? T.ACT_SUCCESS : T.ACT_FAIL, false);
        }
        if (kind == T.TYPE_TRANSFER_NATIVE) {
            return (_transferNative(runId, node), false);
        }
        if (kind == T.TYPE_TRANSFER_ERC20) {
            return (_transferErc20(runId, node), false);
        }
        if (kind == T.TYPE_APPROVE) {
            run.waitKind = T.WAIT_APPROVE;
            run.approvalCount = 0;
            address[] storage list = _approvers[run.workflowId][nodeIndex];
            for (uint256 i = 0; i < list.length; i++) {
                _approved[runId][nodeIndex][list[i]] = false;
            }
            return (T.ACT_WAIT, true);
        }
        if (kind == T.TYPE_AGENT) {
            run.waitKind = T.WAIT_AGENT;
            address fulfiller = node.account == address(0) ? _workflows[run.workflowId].owner : node.account;
            emit AgentRequested(runId, nodeIndex, fulfiller);
            return (T.ACT_WAIT, true);
        }
        if (kind == T.TYPE_ADAPTER) {
            return _execAdapter(runId, nodeIndex, node);
        }
        revert UnknownNodeType();
    }

    function _transferNative(uint256 runId, T.Node storage node) private returns (uint8) {
        T.Run storage run = _runs[runId];
        address to = node.account == address(0) ? run.starter : node.account;
        uint256 amount = node.amount;
        if (amount == 0 || run.escrow < amount) {
            return _retryOrFail(run, node);
        }
        run.escrow -= amount;
        (bool ok,) = to.call{value: amount}("");
        if (!ok) {
            run.escrow += amount;
            return _retryOrFail(run, node);
        }
        emit NativeTransferred(runId, to, amount);
        return T.ACT_SUCCESS;
    }

    function _transferErc20(uint256 runId, T.Node storage node) private returns (uint8) {
        T.Run storage run = _runs[runId];
        address to = node.account == address(0) ? run.starter : node.account;
        uint256 inventory = _tokenInventory[run.workflowId][node.token];
        if (node.amount == 0 || inventory < node.amount) {
            return _retryOrFail(run, node);
        }
        _tokenInventory[run.workflowId][node.token] = inventory - node.amount;
        if (!_safeTransfer(node.token, to, node.amount)) {
            _tokenInventory[run.workflowId][node.token] += node.amount;
            return _retryOrFail(run, node);
        }
        emit TokenTransferred(runId, node.token, to, node.amount);
        return T.ACT_SUCCESS;
    }

    function _retryOrFail(T.Run storage run, T.Node storage node) private returns (uint8) {
        if (run.retriesUsed + 1 < node.maxRetries) {
            run.retriesUsed += 1;
            return T.ACT_RETRY;
        }
        run.retriesUsed = 0;
        return T.ACT_FAIL;
    }

    function _execAdapter(uint256 runId, uint16 nodeIndex, T.Node storage node) private returns (uint8, bool) {
        T.Run storage run = _runs[runId];
        uint256[] memory slots = new uint256[](T.SHARED_SLOTS);
        for (uint8 i = 0; i < T.SHARED_SLOTS; i++) {
            slots[i] = _shared[runId][i];
        }
        try IFlowmaticNode(node.adapter).exec(runId, run.workflowId, nodeIndex, run.starter, slots) returns (
            uint8 action, uint8[] memory writeSlots, uint256[] memory writeValues
        ) {
            if (writeSlots.length != writeValues.length || action == T.ACT_WAIT) {
                return (_retryOrFail(run, node), false);
            }
            for (uint256 i = 0; i < writeSlots.length; i++) {
                if (writeSlots[i] >= T.SHARED_SLOTS) return (_retryOrFail(run, node), false);
            }
            for (uint256 i = 0; i < writeSlots.length; i++) {
                _shared[runId][writeSlots[i]] = writeValues[i];
                emit SharedWritten(runId, writeSlots[i], writeValues[i]);
            }
            if (action == T.ACT_RETRY) {
                (bool hasRetry,) = _lookupSuccessor(run.workflowId, nodeIndex, T.ACT_RETRY);
                if (hasRetry) return (T.ACT_RETRY, false);
                return (_retryOrFail(run, node), false);
            }
            return (action, false);
        } catch {
            return (_retryOrFail(run, node), false);
        }
    }

    function _safeTransfer(address token, address to, uint256 amount) private returns (bool) {
        (bool ok, bytes memory data) = token.call(abi.encodeWithSelector(0xa9059cbb, to, amount));
        return _tokenCallOk(ok, data);
    }

    function _safeTransferFrom(address token, address from, address to, uint256 amount) private returns (bool) {
        (bool ok, bytes memory data) = token.call(abi.encodeWithSelector(0x23b872dd, from, to, amount));
        return _tokenCallOk(ok, data);
    }

    function _tokenCallOk(bool ok, bytes memory data) private pure returns (bool) {
        if (!ok) return false;
        if (data.length == 0) return true;
        if (data.length < 32) return false;
        return abi.decode(data, (bool));
    }

    function _successor(uint256 workflowId, uint16 source, uint8 action) private view returns (uint16) {
        (, uint16 target) = _lookupSuccessor(workflowId, source, action);
        return target;
    }

    function _lookupSuccessor(uint256 workflowId, uint16 source, uint8 action)
        private
        view
        returns (bool found, uint16 target)
    {
        T.EdgeDef[] storage edges = _edges[workflowId];
        for (uint256 i = 0; i < edges.length; i++) {
            if (edges[i].source == source && edges[i].action == action) {
                return (true, edges[i].target);
            }
        }
        return (false, T.END_NODE);
    }

    function _terminalStatus(uint8 action) private pure returns (uint8) {
        if (action == T.ACT_FAIL || action == T.ACT_REJECTED) return T.ST_FAILED;
        return T.ST_DONE;
    }

    function _finish(uint256 runId, uint8 status) private {
        T.Run storage run = _runs[runId];
        run.status = status;
        run.waitKind = T.WAIT_NONE;
        emit RunFinished(runId, status, run.lastAction, run.steps);
        uint256 refund = run.escrow;
        if (refund == 0) return;
        run.escrow = 0;
        (bool ok,) = run.starter.call{value: refund}("");
        if (!ok) {
            run.escrow = refund;
            emit EscrowClaimable(runId, run.starter, refund);
            return;
        }
        emit EscrowRefunded(runId, run.starter, refund);
    }

    function _requireOwner(uint256 workflowId) private view returns (T.Workflow storage wf) {
        wf = _workflows[workflowId];
        if (wf.owner == address(0)) revert WorkflowMissing();
        if (wf.owner != msg.sender) revert NotWorkflowOwner();
        if (wf.locked) revert ConfigFrozen();
    }

    function _requireRun(uint256 runId) private view returns (T.Run storage run) {
        run = _runs[runId];
        if (run.workflowId == 0) revert RunMissing();
    }

    function _requireWaiting(uint256 runId, uint8 waitKind) private view returns (T.Run storage run) {
        run = _requireRun(runId);
        if (run.status != T.ST_WAITING || run.waitKind != waitKind) revert RunNotWaiting();
        if (block.timestamp > uint256(run.startedAt) + uint256(_workflows[run.workflowId].timeoutSeconds)) {
            revert RunNotActive();
        }
    }

    function _isApprover(uint256 workflowId, uint16 nodeIndex, address who) private view returns (bool) {
        address[] storage list = _approvers[workflowId][nodeIndex];
        for (uint256 i = 0; i < list.length; i++) {
            if (list[i] == who) return true;
        }
        return false;
    }
}
