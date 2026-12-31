// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {FlowmaticEngine} from "../FlowmaticEngine.sol";

contract ViewReadingReceiver {
    FlowmaticEngine public engine;
    uint256 public runId;
    bool public sawRun;

    function arm(FlowmaticEngine engine_, uint256 runId_) external {
        engine = engine_;
        runId = runId_;
    }

    receive() external payable {
        engine.getRun(runId);
        sawRun = true;
    }
}
