plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.axolotlflowdev.game"
    compileSdk = 34
    ndkVersion = "25.2.9519653"

    defaultConfig {
        applicationId = "com.axolotlflowdev.game"
        minSdk = 19
        targetSdk = 34
        versionCode = 1
        versionName = "1.0.0"

        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86", "x86_64")
        }

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++14 -O3"
            }
        }
    }

    buildFeatures {
        buildConfig = true
    }

    flavorDimensions += "gfx"
    productFlavors {
        create("legacyGles") {
            dimension = "gfx"
            minSdk = 19
            buildConfigField("boolean", "USE_VULKAN", "false")
            externalNativeBuild {
                cmake {
                    arguments += "-DAXOLOTL_USE_VULKAN=OFF"
                }
            }
        }
        create("modernVulkan") {
            dimension = "gfx"
            minSdk = 29
            buildConfigField("boolean", "USE_VULKAN", "true")
            externalNativeBuild {
                cmake {
                    arguments += "-DAXOLOTL_USE_VULKAN=ON"
                }
            }
        }
    }

    buildTypes {
        release {
            signingConfig = signingConfigs.getByName("debug")
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        debug {
            isMinifyEnabled = false
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
}
