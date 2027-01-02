// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {StdInvariant} from "forge-std/StdInvariant.sol";
import {Test} from "forge-std/Test.sol";
import {FlowmaticEngine} from "../src/FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../src/FlowmaticTypes.sol";
import {FlowmaticHandler} from "./handlers/FlowmaticHandler.sol";

contract FlowmaticInvariantTest is StdInvariant, Test {
    FlowmaticEngine internal engine;
    FlowmaticHandler internal handler;

    function setUp() public {
        engine = new FlowmaticEngine();
        handler = new FlowmaticHandler(engine);
        targetContract(address(handler));
    }

    function invariant_stepsNeverExceedMax() public view {
        uint256 n = handler.runCount();
        for (uint256 i = 0; i < n; i++) {
            uint256 runId = handler.runIds(i);
            T.Run memory run = engine.getRun(runId);
            T.Workflow memory wf = engine.getWorkflow(run.workflowId);
            assertLe(run.steps, wf.maxSteps);
        }
    }

    function invariant_terminalRunsStayTerminal() public view {
        uint256 n = handler.runCount();
        for (uint256 i = 0; i < n; i++) {
            uint256 runId = handler.runIds(i);
            uint8 status = engine.getRun(runId).status;
            if (handler.wasTerminal(runId)) {
                assertTrue(
                    status == T.ST_DONE || status == T.ST_FAILED || status == T.ST_MAX_STEPS || status == T.ST_TIMEOUT
                );
            }
        }
    }

    function invariant_sharedSlotsStayInRange() public view {
        uint256 n = handler.runCount();
        for (uint256 i = 0; i < n; i++) {
            uint256 runId = handler.runIds(i);
            for (uint8 slot = 0; slot < T.SHARED_SLOTS; slot++) {
                engine.getShared(runId, slot);
            }
        }
    }

    function invariant_lockedWorkflowsKeepOwner() public view {
        uint256 wf = handler.workflowId();
        if (wf == 0) return;
        T.Workflow memory workflow = engine.getWorkflow(wf);
        assertEq(workflow.owner, handler.owner());
        assertTrue(workflow.locked);
    }
}
