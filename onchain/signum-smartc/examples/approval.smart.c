#program name FlowmaticPay
#program description Flowmatic on-chain workflow runtime for Signum SmartC
#program activationAmount 2.0
#program codeStackPages 1
#program userStackPages 1

#pragma maxAuxVars 6
#pragma maxConstVars 4
#pragma optimizationLevel 2
#pragma version 2.3.0

// Flowmatic SmartC runtime.
// Nodes run prep -> exec -> post. The action returned by post selects the
// successor edge. A missing successor, or a target of 0, ends the run.
// Each activating transaction advances the current node, up to maxStepsPerTx.

#define MAX_NODES 8
#define MAX_EDGES 16
#define SHARED_SLOTS 8

#define OP_START 1
#define OP_STEP 2
#define OP_SIGNAL 3
#define OP_SET_NODE 10
#define OP_SET_NODE2 11
#define OP_SET_EDGE 12
#define OP_SET_START 13
#define OP_SET_LIMITS 14
#define OP_LOCK 15
#define OP_RESET 16

#define ACT_DEFAULT 0
#define ACT_SUCCESS 1
#define ACT_FAIL 2
#define ACT_APPROVED 3
#define ACT_REJECTED 4
#define ACT_RETRY 5
#define ACT_WAIT 99

#define TYPE_NOP 1
#define TYPE_STORE 2
#define TYPE_ADD 3
#define TYPE_CHECK_GE 4
#define TYPE_CHECK_AMOUNT 5
#define TYPE_CHECK_SENDER 6
#define TYPE_SEND_SIGNA 7
#define TYPE_SEND_TOKEN 8
#define TYPE_EMIT 9
#define TYPE_WAIT 10
#define TYPE_BATCH 11
#define TYPE_USER 100

#define ST_IDLE 0
#define ST_RUNNING 1
#define ST_WAITING 2
#define ST_DONE 3
#define ST_FAILED 4
#define ST_MAX_STEPS 5
#define ST_TIMEOUT 6

#define END_NODE 0

long owner = 0;
long configLocked = 0;
long startNode = 0;
long nodeCount = 0;
long edgeCount = 0;
long maxSteps = 0;
long maxStepsPerTx = 0;
long timeoutBlocks = 0;
long allowPublicStart = 0;

long status = 0;
long currentNode = 0;
long lastAction = 0;
long steps = 0;
long startBlock = 0;
long lastSender = 0;
long lastAmount = 0;
long lastTxId = 0;
long runSender = 0;
long waitApprover = 0;
long batchCount = 0;

long nodeType[8];
long nodeArg0[8];
long nodeArg1[8];
long nodeArg2[8];
long nodeRetry[8];

long edgeSrc[16];
long edgeAction[16];
long edgeTgt[16];

long shared[8];
long msg[4];
long outMsg[4];

long txId = 0;
long txSender = 0;
long txAmount = 0;

// Graphs baked by the JSON converter replace this hook.
void loadBakedGraph(void) {
}

// Custom node exec. Override in an example by defining FLOWMATIC_USER_EXEC
// before this file is concatenated, or replace this function.
#ifndef FLOWMATIC_USER_EXEC
long userExec(long nodeIndex) {
    nodeIndex = nodeIndex;
    return ACT_FAIL;
}
#endif

long slotOk(long slot) {
    if (slot < 0) {
        return 0;
    }
    if (slot >= SHARED_SLOTS) {
        return 0;
    }
    return 1;
}

long isOwner(long sender) {
    if (sender == owner) {
        return 1;
    }
    return 0;
}

void boot(void) {
    if (owner == 0) {
        owner = getCreator();
    }
    if (maxSteps == 0) {
        maxSteps = 16;
    }
    if (maxStepsPerTx == 0) {
        maxStepsPerTx = 4;
    }
    if (timeoutBlocks == 0) {
        timeoutBlocks = 1440;
    }
}

long findSuccessor(long src, long action) {
    long i = 0;
    while (i < edgeCount) {
        if (edgeSrc[i] == src) {
            if (edgeAction[i] == action) {
                return edgeTgt[i];
            }
        }
        i = i + 1;
    }
    return END_NODE;
}

void emitTo(long account, long code) {
    if (account == 0) {
        account = runSender;
    }
    if (account == 0) {
        account = lastSender;
    }
    outMsg[0] = code;
    outMsg[1] = currentNode;
    outMsg[2] = status;
    outMsg[3] = steps;
    sendMessage(outMsg, account);
}

long execBuiltin(long nodeIndex) {
    long type = nodeType[nodeIndex];
    long a0 = nodeArg0[nodeIndex];
    long a1 = nodeArg1[nodeIndex];
    long a2 = nodeArg2[nodeIndex];
    long recipient;

    if (type == TYPE_NOP) {
        return ACT_SUCCESS;
    }
    if (type == TYPE_STORE) {
        if (slotOk(a0) == 0) {
            return ACT_FAIL;
        }
        shared[a0] = a1;
        return ACT_SUCCESS;
    }
    if (type == TYPE_ADD) {
        if (slotOk(a0) == 0) {
            return ACT_FAIL;
        }
        shared[a0] = shared[a0] + a1;
        return ACT_SUCCESS;
    }
    if (type == TYPE_CHECK_GE) {
        if (slotOk(a0) == 0) {
            return ACT_FAIL;
        }
        if (shared[a0] >= a1) {
            return ACT_SUCCESS;
        }
        return ACT_FAIL;
    }
    if (type == TYPE_CHECK_AMOUNT) {
        if (lastAmount >= a0) {
            return ACT_SUCCESS;
        }
        return ACT_FAIL;
    }
    if (type == TYPE_CHECK_SENDER) {
        if (lastSender == a0) {
            return ACT_SUCCESS;
        }
        return ACT_FAIL;
    }
    if (type == TYPE_SEND_SIGNA) {
        recipient = a1;
        if (recipient == 0) {
            recipient = runSender;
        }
        if (recipient == 0) {
            recipient = lastSender;
        }
        if (a0 <= 0) {
            return ACT_FAIL;
        }
        if (getCurrentBalance() < a0) {
            return ACT_FAIL;
        }
        sendAmount(a0, recipient);
        return ACT_SUCCESS;
    }
    if (type == TYPE_SEND_TOKEN) {
        recipient = a2;
        if (recipient == 0) {
            recipient = runSender;
        }
        if (recipient == 0) {
            recipient = lastSender;
        }
        if (a0 <= 0) {
            return ACT_FAIL;
        }
        if (getAssetBalance(a1) < a0) {
            return ACT_FAIL;
        }
        sendQuantity(a0, a1, recipient);
        return ACT_SUCCESS;
    }
    if (type == TYPE_EMIT) {
        emitTo(a1, a0);
        return ACT_SUCCESS;
    }
    if (type == TYPE_WAIT) {
        waitApprover = a0;
        return ACT_WAIT;
    }
    if (type == TYPE_BATCH) {
        if (slotOk(a0) == 0) {
            return ACT_FAIL;
        }
        shared[a0] = shared[a0] + 1;
        batchCount = shared[a0];
        if (shared[a0] >= a1) {
            return ACT_SUCCESS;
        }
        return ACT_RETRY;
    }
    if (type == TYPE_USER) {
        return userExec(nodeIndex);
    }
    return ACT_FAIL;
}

long runOneNode(void) {
    long nodeIndex;
    long action;
    long attempts;
    long maxAttempts;

    if (currentNode <= 0) {
        status = ST_DONE;
        return 0;
    }
    if (currentNode > nodeCount) {
        status = ST_FAILED;
        return 0;
    }

    nodeIndex = currentNode - 1;
    maxAttempts = nodeRetry[nodeIndex];
    if (maxAttempts < 1) {
        maxAttempts = 1;
    }

    // FAIL from a check is a branch, not a retry. Retries apply only to
    // send actions that can fail because the contract balance is short.
    attempts = 0;
    action = ACT_FAIL;
    while (attempts < maxAttempts) {
        action = execBuiltin(nodeIndex);
        if (action != ACT_FAIL) {
            attempts = maxAttempts;
        } else {
            if (nodeType[nodeIndex] != TYPE_SEND_SIGNA) {
                if (nodeType[nodeIndex] != TYPE_SEND_TOKEN) {
                    attempts = maxAttempts;
                } else {
                    attempts = attempts + 1;
                }
            } else {
                attempts = attempts + 1;
            }
        }
    }

    lastAction = action;
    steps = steps + 1;

    if (action == ACT_WAIT) {
        status = ST_WAITING;
        return 0;
    }

    currentNode = findSuccessor(currentNode, action);
    if (currentNode == END_NODE) {
        if (action == ACT_FAIL) {
            status = ST_FAILED;
        } else {
            status = ST_DONE;
        }
        return 0;
    }
    return 1;
}

void advance(void) {
    long budget = 0;
    long keepGoing = 1;
    long now = getCurrentBlockheight();

    if (status != ST_RUNNING) {
        return;
    }
    while (keepGoing == 1) {
        if (steps >= maxSteps) {
            status = ST_MAX_STEPS;
            keepGoing = 0;
        } else {
            if (now - startBlock > timeoutBlocks) {
                status = ST_TIMEOUT;
                keepGoing = 0;
            } else {
                if (budget >= maxStepsPerTx) {
                    keepGoing = 0;
                } else {
                    keepGoing = runOneNode();
                    budget = budget + 1;
                }
            }
        }
    }
}

void startRun(void) {
    if (nodeCount <= 0) {
        status = ST_FAILED;
        return;
    }
    if (startNode <= 0) {
        status = ST_FAILED;
        return;
    }
    status = ST_RUNNING;
    currentNode = startNode;
    lastAction = ACT_DEFAULT;
    steps = 0;
    startBlock = getCurrentBlockheight();
    runSender = txSender;
    waitApprover = 0;
    batchCount = 0;
    advance();
}

void applySignal(long action) {
    if (status != ST_WAITING) {
        return;
    }
    if (waitApprover != 0) {
        if (txSender != waitApprover) {
            return;
        }
    } else {
        if (isOwner(txSender) == 0) {
            return;
        }
    }
    lastAction = action;
    currentNode = findSuccessor(currentNode, action);
    if (currentNode == END_NODE) {
        if (action == ACT_FAIL) {
            status = ST_FAILED;
        } else {
            if (action == ACT_REJECTED) {
                status = ST_FAILED;
            } else {
                status = ST_DONE;
            }
        }
        return;
    }
    status = ST_RUNNING;
    advance();
}

void configureNode(void) {
    long index = msg[1];
    if (index < 1) {
        return;
    }
    if (index > MAX_NODES) {
        return;
    }
    nodeType[index - 1] = msg[2];
    nodeArg0[index - 1] = msg[3];
    if (index > nodeCount) {
        nodeCount = index;
    }
}

void configureNode2(void) {
    long index = msg[1];
    if (index < 1) {
        return;
    }
    if (index > MAX_NODES) {
        return;
    }
    nodeArg1[index - 1] = msg[2];
    nodeArg2[index - 1] = msg[3];
}

void configureEdge(void) {
    long slot = edgeCount;
    if (slot >= MAX_EDGES) {
        return;
    }
    edgeSrc[slot] = msg[1];
    edgeAction[slot] = msg[2];
    edgeTgt[slot] = msg[3];
    edgeCount = edgeCount + 1;
}

void handleTx(void) {
    long op = msg[0];

    lastTxId = txId;
    lastSender = txSender;
    lastAmount = txAmount;

    if (op == OP_SET_NODE) {
        if (isOwner(txSender) == 1) {
            if (configLocked == 0) {
                configureNode();
            }
        }
        return;
    }
    if (op == OP_SET_NODE2) {
        if (isOwner(txSender) == 1) {
            if (configLocked == 0) {
                configureNode2();
            }
        }
        return;
    }
    if (op == OP_SET_EDGE) {
        if (isOwner(txSender) == 1) {
            if (configLocked == 0) {
                configureEdge();
            }
        }
        return;
    }
    if (op == OP_SET_START) {
        if (isOwner(txSender) == 1) {
            if (configLocked == 0) {
                startNode = msg[1];
            }
        }
        return;
    }
    if (op == OP_SET_LIMITS) {
        if (isOwner(txSender) == 1) {
            if (configLocked == 0) {
                if (msg[1] > 0) {
                    maxSteps = msg[1];
                }
                if (msg[2] > 0) {
                    maxStepsPerTx = msg[2];
                }
                if (msg[3] > 0) {
                    timeoutBlocks = msg[3];
                }
            }
        }
        return;
    }
    if (op == OP_LOCK) {
        if (isOwner(txSender) == 1) {
            configLocked = 1;
        }
        return;
    }
    if (op == OP_RESET) {
        if (isOwner(txSender) == 1) {
            status = ST_IDLE;
            currentNode = 0;
            lastAction = 0;
            steps = 0;
            waitApprover = 0;
            runSender = 0;
        }
        return;
    }
    if (op == OP_START) {
        if (allowPublicStart == 0) {
            if (isOwner(txSender) == 0) {
                return;
            }
        }
        if (status == ST_RUNNING) {
            return;
        }
        if (status == ST_WAITING) {
            return;
        }
        if (slotOk(0) == 1) {
            shared[0] = msg[1];
        }
        startRun();
        return;
    }
    if (op == OP_STEP) {
        if (status == ST_RUNNING) {
            advance();
        }
        return;
    }
    if (op == OP_SIGNAL) {
        applySignal(msg[1]);
        return;
    }
}

void catch(void) {
    sendBalance(getCreator());
}

boot();
// BAKED_GRAPH_BEGIN
startNode = 1;
nodeCount = 5;
edgeCount = 8;
maxSteps = 8;
maxStepsPerTx = 4;
timeoutBlocks = 1440;
allowPublicStart = 1;
configLocked = 1;
nodeType[0] = 5;
nodeArg0[0] = 100000000;
nodeArg1[0] = 0;
nodeArg2[0] = 0;
nodeRetry[0] = 1;
nodeType[1] = 10;
nodeArg0[1] = 0;
nodeArg1[1] = 0;
nodeArg2[1] = 0;
nodeRetry[1] = 1;
nodeType[2] = 7;
nodeArg0[2] = 25000000;
nodeArg1[2] = 0;
nodeArg2[2] = 0;
nodeRetry[2] = 2;
nodeType[3] = 9;
nodeArg0[3] = 1;
nodeArg1[3] = 0;
nodeArg2[3] = 0;
nodeRetry[3] = 1;
nodeType[4] = 9;
nodeArg0[4] = 2;
nodeArg1[4] = 0;
nodeArg2[4] = 0;
nodeRetry[4] = 1;
edgeSrc[0] = 1;
edgeAction[0] = 1;
edgeTgt[0] = 2;
edgeSrc[1] = 1;
edgeAction[1] = 2;
edgeTgt[1] = 5;
edgeSrc[2] = 2;
edgeAction[2] = 3;
edgeTgt[2] = 3;
edgeSrc[3] = 2;
edgeAction[3] = 4;
edgeTgt[3] = 5;
edgeSrc[4] = 3;
edgeAction[4] = 1;
edgeTgt[4] = 4;
edgeSrc[5] = 3;
edgeAction[5] = 2;
edgeTgt[5] = 5;
edgeSrc[6] = 4;
edgeAction[6] = 1;
edgeTgt[6] = 0;
edgeSrc[7] = 5;
edgeAction[7] = 1;
edgeTgt[7] = 0;
// BAKED_GRAPH_END

void main(void) {
    boot();
    while ((txId = getNextTx()) != 0) {
        txSender = getSender(txId);
        txAmount = getAmount(txId);
        readShortMessage(txId, msg, 4);
        handleTx();
    }
}
