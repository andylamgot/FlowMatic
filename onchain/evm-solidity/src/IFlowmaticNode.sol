// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

interface IFlowmaticNode {
    function exec(uint256 runId, uint256 workflowId, uint16 nodeIndex, address starter, uint256[] calldata sharedSlots)
        external
        returns (uint8 action, uint8[] memory writeSlots, uint256[] memory writeValues);
}
