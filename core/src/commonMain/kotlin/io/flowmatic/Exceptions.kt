package io.flowmatic

open class FlowmaticException(message: String, cause: Throwable? = null) : RuntimeException(message, cause)

class FlowConfigurationException(message: String) : FlowmaticException(message)

class WorkflowCompileException(message: String) : FlowmaticException(message)

class FlowTimeoutException(message: String) : FlowmaticException(message)

class MaxStepsExceededException(message: String) : FlowmaticException(message)
