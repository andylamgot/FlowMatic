// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {FlowmaticEngine} from "../FlowmaticEngine.sol";

contract ReentrantReceiver {
    FlowmaticEngine public engine;
    uint256 public runId;
    bool public attacked;

    function arm(FlowmaticEngine engine_, uint256 runId_) external {
        engine = engine_;
        runId = runId_;
    }

    receive() external payable {
        if (!attacked && address(engine) != address(0)) {
            attacked = true;
            engine.step(runId);
        }
    }

    function withdraw() external {
        (bool ok,) = msg.sender.call{value: address(this).balance}("");
        require(ok);
    }
}
