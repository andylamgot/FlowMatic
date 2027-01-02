// SPDX-License-Identifier: MIT
pragma solidity ^0.8.28;

import {FlowmaticEngine} from "../FlowmaticEngine.sol";

contract ReentrantERC20 {
    mapping(address => uint256) public balanceOf;
    mapping(address => mapping(address => uint256)) public allowance;
    FlowmaticEngine public engine;
    uint256 public runId;
    bool public attacked;

    function mint(address to, uint256 amount) external {
        balanceOf[to] += amount;
    }

    function arm(FlowmaticEngine engine_, uint256 runId_) external {
        engine = engine_;
        runId = runId_;
    }

    function approve(address spender, uint256 amount) external returns (bool) {
        allowance[msg.sender][spender] = amount;
        return true;
    }

    function transferFrom(address from, address to, uint256 amount) external returns (bool) {
        uint256 allowed = allowance[from][msg.sender];
        if (allowed < amount || balanceOf[from] < amount) return false;
        allowance[from][msg.sender] = allowed - amount;
        balanceOf[from] -= amount;
        balanceOf[to] += amount;
        return true;
    }

    function transfer(address to, uint256 amount) external returns (bool) {
        if (balanceOf[msg.sender] < amount) return false;
        balanceOf[msg.sender] -= amount;
        balanceOf[to] += amount;
        if (!attacked && address(engine) != address(0)) {
            attacked = true;
            engine.step(runId);
        }
        return true;
    }
}
