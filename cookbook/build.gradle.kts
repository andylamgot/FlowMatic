plugins {
    kotlin("multiplatform")
    kotlin("plugin.serialization")
}

kotlin {
    jvm {
        compilations.all {
            compileTaskProvider.configure {
                compilerOptions {
                    jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17)
                }
            }
        }
        testRuns["test"].executionTask.configure {
            useJUnitPlatform()
        }
    }

    sourceSets {
        val jvmMain by getting {
            kotlin.srcDir("shared")
            kotlin.srcDir("hello")
            kotlin.srcDir("reverse-prompt")
            kotlin.srcDir("reverse-courses")
            kotlin.srcDir("foreword")
            kotlin.srcDir("reverse-mind")
            kotlin.srcDir("sigdao-reward")
            dependencies {
                implementation(project(":core"))
                implementation("org.jetbrains.kotlinx:kotlinx-coroutines-core:1.10.2")
                implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.9.0")
            }
        }
        jvmTest.dependencies {
            implementation(kotlin("test-junit5"))
            implementation("org.junit.jupiter:junit-jupiter:5.11.4")
            implementation("org.jetbrains.kotlinx:kotlinx-coroutines-test:1.10.2")
        }
    }
}

tasks.named<Test>("jvmTest") {
    useJUnitPlatform()
    workingDir = rootProject.projectDir
}

fun registerCookbookRun(taskName: String, mainClassName: String, exampleDir: String) {
    tasks.register<JavaExec>(taskName) {
        group = "cookbook"
        classpath = kotlin.jvm().compilations.getByName("main").output.allOutputs +
            configurations.getByName("jvmRuntimeClasspath")
        mainClass.set(mainClassName)
        workingDir = file(exampleDir)
    }
}

registerCookbookRun("runHello", "io.flowmatic.cookbook.hello.HelloKt", "hello")
registerCookbookRun("runReversePrompt", "io.flowmatic.cookbook.reverseprompt.ReversePromptKt", "reverse-prompt")
registerCookbookRun("runReverseCourses", "io.flowmatic.cookbook.reversecourses.ReverseCoursesKt", "reverse-courses")
registerCookbookRun("runForeword", "io.flowmatic.cookbook.foreword.ForewordKt", "foreword")
registerCookbookRun("runReverseMind", "io.flowmatic.cookbook.reversemind.ReverseMindKt", "reverse-mind")
registerCookbookRun("runSigdaoReward", "io.flowmatic.cookbook.reward.SigdaoRewardKt", "sigdao-reward")
