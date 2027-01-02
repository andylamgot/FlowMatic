// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {Test} from "forge-std/Test.sol";
import {FlowmaticEngine} from "../src/FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../src/FlowmaticTypes.sol";

contract ConverterCalldataTest is Test {
    function test_branchingCalldataRegisters() public {
        string memory raw = vm.readFile("examples/branching.calldata.json");
        bytes memory data = vm.parseJsonBytes(raw, ".calldata");
        FlowmaticEngine engine = new FlowmaticEngine();
        (bool ok, bytes memory ret) = address(engine).call(data);
        assertTrue(ok);
        uint256 workflowId = abi.decode(ret, (uint256));
        engine.lockWorkflow(workflowId);
        uint256 runId = engine.startRun(workflowId);
        assertEq(engine.getShared(runId, 0), 5);
        assertEq(engine.getShared(runId, 1), 200);
        assertEq(engine.getRun(runId).status, T.ST_DONE);
    }
}
