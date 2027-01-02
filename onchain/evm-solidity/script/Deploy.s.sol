// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {Script} from "forge-std/Script.sol";
import {FlowmaticEngine} from "../src/FlowmaticEngine.sol";

contract Deploy is Script {
    function run() external returns (FlowmaticEngine engine) {
        vm.startBroadcast();
        engine = new FlowmaticEngine();
        vm.stopBroadcast();
    }
}
