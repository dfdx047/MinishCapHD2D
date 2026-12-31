// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import org.gradle.api.tasks.Sync
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
import java.io.File

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
    id("org.jetbrains.kotlin.plugin.serialization")
}

// Version from the single source of truth (repo-root xmake.lua TMC_PC_VERSION).
val tmcVersion: String = run {
    val xmakeLua = File(rootDir, "../xmake.lua")
    if (xmakeLua.exists()) {
        val line = xmakeLua.readLines().firstOrNull { it.contains("TMC_PC_VERSION =") }
        val match = line?.let { Regex("\"([^\"]+)\"").find(it) }
        match?.groupValues?.getOrNull(1) ?: "1.0.0"
    } else {
        "1.0.0"
    }
}

val tmcVersionCode: Int = run {
    val parts = tmcVersion.split('.').map { it.toIntOrNull() ?: 0 }.toMutableList()
    while (parts.size < 4) parts.add(0)
    maxOf(1, parts[0] * 1_000_000 + parts[1] * 10_000 + parts[2] * 100 + parts[3])
}

// Stage public non-ROM defaults + all 20 validated Vulkan 1.1 SPIR-V HD-2D shaders into assets/.
val stagedAssetsDir = layout.buildDirectory.dir("generated/stagedAssets")
val stagePublicAssets = tasks.register<Sync>("stagePublicAssets") {
    into(stagedAssetsDir)
    from("${rootDir}/../assets") {
        include("voxel_shapes.json")
        into("defaults")
    }
    from("${rootDir}/../assets") {
        include("rando/default.logic")
        into("defaults/assets")
    }
    from("${rootDir}/../assets/lang/pt_br") {
        include("*.bin")
        into("lang/pt_br")
    }
    from("${rootDir}/../port/hd2d/shaders/build") {
        include("*.spv")
        into("shaders")
    }
    from("${rootDir}/../port/shaders/build") {
        include("*.spv")
        exclude("voxel.vert.spv", "voxel.frag.spv")
        into("shaders")
    }
}
tasks.named("preBuild").configure { dependsOn(stagePublicAssets) }

android {
    namespace = "dev.picori.tmc"
    compileSdk = 37

    defaultConfig {
        applicationId = "dev.picori.tmc"
        minSdk = 29
        targetSdk = 37
        versionCode = tmcVersionCode
        versionName = "$tmcVersion-hd2d"

        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        buildConfigField("String", "ENGINE_VERSION", "\"$tmcVersion\"")
    }

    sourceSets {
        getByName("main") {
            jniLibs.srcDirs("${rootDir}/../build/android")
            assets.srcDir(stagedAssetsDir)
        }
    }

    val ksFile = System.getenv("TMC_KEYSTORE_FILE")
    val ksPass = System.getenv("TMC_KEYSTORE_PASSWORD")
    signingConfigs {
        if (!ksFile.isNullOrBlank()) {
            create("picoriRelease") {
                storeFile = file(ksFile)
                storePassword = ksPass
                keyAlias = System.getenv("TMC_KEY_ALIAS") ?: "tmc"
                keyPassword = System.getenv("TMC_KEY_PASSWORD") ?: ksPass
            }
        }
    }

    buildTypes {
        debug {
            isDebuggable = true
            isMinifyEnabled = false
        }
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
            signingConfig = if (!ksFile.isNullOrBlank()) {
                signingConfigs.getByName("picoriRelease")
            } else {
                signingConfigs.getByName("debug")
            }
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    packaging {
        jniLibs {
            // Keep libmain.so uncompressed so Android 15+ 16 KB page alignment
            // is preserved inside the APK.
            useLegacyPackaging = false
        }
        resources {
            excludes += listOf(
                "META-INF/AL2.0",
                "META-INF/LGPL2.1"
            )
        }
    }

    testOptions {
        unitTests {
            isReturnDefaultValues = true
            all {
                it.maxParallelForks = 1
                it.maxHeapSize = "1280m"
            }
        }
    }

    lint {
        abortOnError = false
        warningsAsErrors = false
        disable += listOf(
            "GradleDependency",
            "NewerVersionAvailable",
            "OldTargetApi",
            "AndroidGradlePluginVersion"
        )
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_17)
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2025.09.00")
    implementation(composeBom)

    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.appcompat:appcompat:1.7.0")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.7")
    implementation("androidx.lifecycle:lifecycle-viewmodel-compose:2.8.7")
    implementation("androidx.savedstate:savedstate-ktx:1.2.1")

    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.animation:animation")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")

    implementation("androidx.datastore:datastore-preferences:1.1.7")
    implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.7.3")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.10.2")

    debugImplementation("androidx.compose.ui:ui-tooling")

    testImplementation("junit:junit:4.13.2")
    testImplementation("org.jetbrains.kotlinx:kotlinx-coroutines-test:1.10.2")
}
