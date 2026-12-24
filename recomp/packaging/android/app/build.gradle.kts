plugins {
    id("com.android.application")
}

val fhVersionName = (project.findProperty("fhVersionName") as String?) ?: "0.0.10"
val fhVersionCode = ((project.findProperty("fhVersionCode") as String?) ?: "10").toInt()
val fhSdl3Src = (project.findProperty("fhSdl3Src") as String?)
    ?: System.getenv("FH_SDL3_SRC")
    ?: file("../../build-android/SDL3-3.4.0").absolutePath
val fhDisc = (project.findProperty("fhDisc") as String?)
    ?: System.getenv("FH_DISC")
    ?: ""

val releaseKeystore = System.getenv("PROJECTGAUNTLET_KEYSTORE")?.takeIf { it.isNotBlank() }?.let { file(it) }
val releaseStorePassword = System.getenv("PROJECTGAUNTLET_KEYSTORE_PASSWORD")
val releaseKeyAlias = System.getenv("PROJECTGAUNTLET_KEY_ALIAS")
val releaseKeyPassword = System.getenv("PROJECTGAUNTLET_KEY_PASSWORD")
val hasReleaseSigning = releaseKeystore?.isFile == true &&
    !releaseStorePassword.isNullOrBlank() &&
    !releaseKeyAlias.isNullOrBlank() &&
    !releaseKeyPassword.isNullOrBlank()

android {
    namespace = "org.danimanx.projectgauntlet"
    compileSdk = 36
    ndkVersion = "27.0.12077973"

    defaultConfig {
        applicationId = "org.danimanx.projectgauntlet"
        minSdk = 26
        targetSdk = 36
        versionCode = fhVersionCode
        versionName = fhVersionName

        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        externalNativeBuild {
            cmake {
                val args = mutableListOf(
                    "-DANDROID_STL=c++_shared",
                    "-DCMAKE_BUILD_TYPE=Release",
                    "-DFH_PACKAGE=ON",
                    "-DFH_SDL3_SRC=$fhSdl3Src"
                )
                if (fhDisc.isNotBlank()) {
                    args += "-DFH_DISC=$fhDisc"
                }
                arguments += args
                cFlags += listOf("-O3", "-DNDEBUG", "-fomit-frame-pointer")
                cppFlags += listOf("-O3", "-DNDEBUG", "-fomit-frame-pointer")
                targets += listOf("SDL3-shared", "projectgauntlet")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            java.srcDirs(
                "src/main/java",
                "$fhSdl3Src/android-project/app/src/main/java"
            )
            assets.srcDirs(
                "src/main/assets",
                "../../../assets"
            )
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    signingConfigs {
        if (hasReleaseSigning) {
            create("release") {
                storeFile = releaseKeystore
                storePassword = releaseStorePassword
                keyAlias = releaseKeyAlias
                keyPassword = releaseKeyPassword
                enableV1Signing = true
                enableV2Signing = true
                enableV3Signing = true
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            isShrinkResources = false
            signingConfig = signingConfigs.findByName("release") ?: signingConfigs.getByName("debug")
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }
}
