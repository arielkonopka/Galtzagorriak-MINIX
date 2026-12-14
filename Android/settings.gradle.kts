pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        mavenCentral()
        google()
    }
}
rootProject.name = "galtzagorriak-android"
include(":core")
// The Android application module needs the Android SDK. Pass -PwithApp (or
// set ANDROID_HOME and use Android Studio) to include it; the pure-Kotlin
// :core module builds and tests everywhere with just a JDK.
if (providers.gradleProperty("withApp").isPresent || System.getenv("ANDROID_HOME") != null) {
    include(":app")
}
