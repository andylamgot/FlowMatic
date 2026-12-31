// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {IFlowmaticNode} from "../IFlowmaticNode.sol";
import {FlowmaticTypes as T} from "../FlowmaticTypes.sol";

contract StoreAdapter is IFlowmaticNode {
    uint8 public immutable slot;
    uint256 public immutable value;
    uint8 public immutable action;

    constructor(uint8 slot_, uint256 value_, uint8 action_) {
        slot = slot_;
        value = value_;
        action = action_ == 0 ? T.ACT_SUCCESS : action_;
    }

    function exec(uint256, uint256, uint16, address, uint256[] calldata)
        external
        view
        returns (uint8, uint8[] memory writeSlots, uint256[] memory writeValues)
    {
        writeSlots = new uint8[](1);
        writeValues = new uint256[](1);
        writeSlots[0] = slot;
        writeValues[0] = value;
        return (action, writeSlots, writeValues);
    }
}
