// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

library FlowmaticTypes {
    uint8 internal constant ACT_DEFAULT = 0;
    uint8 internal constant ACT_SUCCESS = 1;
    uint8 internal constant ACT_FAIL = 2;
    uint8 internal constant ACT_APPROVED = 3;
    uint8 internal constant ACT_REJECTED = 4;
    uint8 internal constant ACT_RETRY = 5;
    uint8 internal constant ACT_WAIT = 99;

    uint8 internal constant TYPE_NOP = 1;
    uint8 internal constant TYPE_STORE = 2;
    uint8 internal constant TYPE_ADD = 3;
    uint8 internal constant TYPE_CHECK_GE = 4;
    uint8 internal constant TYPE_CHECK_VALUE = 5;
    uint8 internal constant TYPE_CHECK_SENDER = 6;
    uint8 internal constant TYPE_TRANSFER_NATIVE = 7;
    uint8 internal constant TYPE_TRANSFER_ERC20 = 8;
    uint8 internal constant TYPE_APPROVE = 9;
    uint8 internal constant TYPE_AGENT = 10;
    uint8 internal constant TYPE_ADAPTER = 11;

    uint8 internal constant ST_NONE = 0;
    uint8 internal constant ST_RUNNING = 1;
    uint8 internal constant ST_WAITING = 2;
    uint8 internal constant ST_DONE = 3;
    uint8 internal constant ST_FAILED = 4;
    uint8 internal constant ST_MAX_STEPS = 5;
    uint8 internal constant ST_TIMEOUT = 6;

    uint16 internal constant END_NODE = 0;
    uint8 internal constant SHARED_SLOTS = 16;
    uint16 internal constant MAX_NODES = 32;
    uint16 internal constant MAX_EDGES = 64;
    uint8 internal constant MAX_APPROVERS = 16;

    struct NodeDef {
        uint8 nodeType;
        uint8 maxRetries;
        uint8 slot;
        uint8 threshold;
        address adapter;
        address token;
        address account;
        uint256 amount;
        uint256 minValue;
        address[] approvers;
    }

    struct EdgeDef {
        uint16 source;
        uint8 action;
        uint16 target;
    }

    struct Node {
        uint8 nodeType;
        uint8 maxRetries;
        uint8 slot;
        uint8 threshold;
        address adapter;
        address token;
        address account;
        uint256 amount;
        uint256 minValue;
    }

    struct Workflow {
        address owner;
        bool locked;
        bool allowPublicStart;
        uint16 startNode;
        uint16 nodeCount;
        uint16 edgeCount;
        uint32 maxSteps;
        uint16 maxStepsPerTx;
        uint64 timeoutSeconds;
        bytes32 graphHash;
    }

    struct Run {
        uint256 workflowId;
        address starter;
        uint16 currentNode;
        uint8 status;
        uint8 lastAction;
        uint8 waitKind;
        uint32 steps;
        uint64 startedAt;
        uint256 paidValue;
        uint256 escrow;
        uint8 retriesUsed;
        uint8 approvalCount;
    }

    uint8 internal constant WAIT_NONE = 0;
    uint8 internal constant WAIT_APPROVE = 1;
    uint8 internal constant WAIT_AGENT = 2;
}
