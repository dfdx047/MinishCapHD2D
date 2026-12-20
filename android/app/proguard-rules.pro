# Minish Cap HD-2D — R8 / ProGuard keep rules
# Preserve all JNI entry points (SDL3 3.4.12 Java glue + HD-2D NativeBridge + GameActivity).

-keep class org.libsdl.app.** { *; }
-keepclassmembers class org.libsdl.app.** { *; }

-keep class dev.picori.tmc.NativeBridge { *; }
-keepclassmembers class dev.picori.tmc.NativeBridge {
    native <methods>;
    *;
}

-keep class dev.picori.tmc.GameActivity { *; }
-keep class dev.picori.tmc.LauncherActivity { *; }

# Keep Kotlinx Serialization DTOs (TelemetrySnapshot)
-keepattributes *Annotation*, InnerClasses
-dontnote kotlinx.serialization.AnnotationsKt
-keepclassmembers class kotlinx.serialization.json.** {
    *** Companion;
}
-keepclasseswithmembers class kotlinx.serialization.json.** {
    kotlinx.serialization.KSerializer serializer(...);
}
-keep,includedescriptorclasses class dev.picori.tmc.TelemetrySnapshot$$serializer { *; }
-keepclassmembers class dev.picori.tmc.TelemetrySnapshot {
    *** Companion;
}
-keepclasseswithmembers class dev.picori.tmc.TelemetrySnapshot {
    kotlinx.serialization.KSerializer serializer(...);
}

# Preserve line numbers in release stack traces for crash triage
-keepattributes SourceFile,LineNumberTable
