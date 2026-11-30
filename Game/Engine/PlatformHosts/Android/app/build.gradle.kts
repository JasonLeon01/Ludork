plugins {
    id("com.android.application")
}

android {
    namespace = "com.ludork.android"
    compileSdk { version = __LUDORK_COMPILE_SDK__ }
    buildToolsVersion = "__LUDORK_BUILD_TOOLS__"
    ndkVersion = "__LUDORK_NDK_VERSION__"

    defaultConfig {
        applicationId = __LUDORK_APPLICATION_ID_LITERAL__
        minSdk = 24
        targetSdk = 36
        versionCode = __LUDORK_VERSION_CODE__
        versionName = __LUDORK_VERSION_NAME_LITERAL__

        ndk {
            abiFilters += "arm64-v8a"
        }
    }

    sourceSets {
        getByName("main") {
            jniLibs.srcDirs("src/main/jniLibs")
        }
    }

    buildTypes {
        getByName("release") {
            isMinifyEnabled = false
        }
    }

    buildFeatures {
        buildConfig = false
    }

    androidResources {
        noCompress += "ldpak"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
            keepDebugSymbols += setOf("**/libludork.so")
        }
    }
}
