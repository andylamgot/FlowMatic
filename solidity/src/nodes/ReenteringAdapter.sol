// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {IFlowmaticNode} from "../IFlowmaticNode.sol";
import {FlowmaticEngine} from "../FlowmaticEngine.sol";
import {FlowmaticTypes as T} from "../FlowmaticTypes.sol";

contract ReenteringAdapter is IFlowmaticNode {
    FlowmaticEngine public immutable engine;

    constructor(FlowmaticEngine engine_) {
        engine = engine_;
    }

    function exec(uint256 runId, uint256, uint16, address, uint256[] calldata)
        external
        returns (uint8, uint8[] memory writeSlots, uint256[] memory writeValues)
    {
        engine.step(runId);
        writeSlots = new uint8[](0);
        writeValues = new uint256[](0);
        return (T.ACT_SUCCESS, writeSlots, writeValues);
    }
}
