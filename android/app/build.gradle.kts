plugins {
    id("com.android.application")
}

android {
    namespace = "io.github.damirusnik.tc2"
    compileSdk = 37

    defaultConfig {
        applicationId = "io.github.damirusnik.tc2"
        minSdk = 29
        targetSdk = 37
        versionCode = 1
        versionName = "0.1"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    testOptions {
        unitTests {
            isIncludeAndroidResources = true
            all {
                it.maxParallelForks = 3
                it.inputs.files(rootProject.file("../ch32/build/sim"), rootProject.file("../ch32/build/page"))      // the tests talk to them
                it.jvmArgs("--add-exports=java.base/jdk.internal.access=ALL-UNNAMED")
                it.testLogging.showStandardStreams = true
            }
        }
    }
}

dependencies {
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.17")
}
