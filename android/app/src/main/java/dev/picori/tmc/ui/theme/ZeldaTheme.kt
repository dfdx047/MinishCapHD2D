// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

/**
 * Hyrule Emerald & Picori Gold — custom atmospheric palette for Minish Cap HD-2D.
 */
object ZeldaColors {
    val ForestBg = Color(0xFF081410)
    val ForestDeep = Color(0xFF050E0B)
    val SurfaceCard = Color(0xFF0E1F18)
    val SurfaceElevated = Color(0xFF142B21)
    val SurfaceGlass = Color(0xFF0B1A14)

    val PicoriGold = Color(0xFFD8B25A)
    val PicoriGoldBright = Color(0xFFF3D480)
    val PicoriGoldDim = Color(0xFF8C7134)

    val HyruleEmerald = Color(0xFF38D98A)
    val HyruleEmeraldDark = Color(0xFF196B44)
    val SunAmber = Color(0xFFE6A832)

    val TextPrimary = Color(0xFFF2F5EC)
    val TextSecondary = Color(0xFFB3C4B8)
    val TextMuted = Color(0xFF7B9484)

    val DangerRed = Color(0xFFE56B6F)
    val WarningAmber = Color(0xFFF4B942)
}

fun Color.safeAlpha(alpha: Float): Color = copy(alpha = alpha.coerceIn(0f, 1f))

private val ZeldaDarkScheme = darkColorScheme(
    primary = ZeldaColors.HyruleEmerald,
    onPrimary = Color(0xFF042114),
    primaryContainer = ZeldaColors.HyruleEmeraldDark,
    onPrimaryContainer = ZeldaColors.TextPrimary,
    secondary = ZeldaColors.PicoriGold,
    onSecondary = Color(0xFF1E1605),
    secondaryContainer = Color(0xFF3B2F13),
    onSecondaryContainer = ZeldaColors.PicoriGoldBright,
    tertiary = ZeldaColors.SunAmber,
    onTertiary = Color(0xFF211603),
    background = ZeldaColors.ForestBg,
    onBackground = ZeldaColors.TextPrimary,
    surface = ZeldaColors.SurfaceCard,
    onSurface = ZeldaColors.TextPrimary,
    surfaceVariant = ZeldaColors.SurfaceElevated,
    onSurfaceVariant = ZeldaColors.TextSecondary,
    outline = ZeldaColors.PicoriGold.safeAlpha(0.32f),
    outlineVariant = ZeldaColors.PicoriGold.safeAlpha(0.16f),
    error = ZeldaColors.DangerRed,
    onError = Color(0xFF2B0708)
)

private val ZeldaTypography = Typography(
    headlineMedium = TextStyle(
        fontFamily = FontFamily.Serif,
        fontWeight = FontWeight.Bold,
        fontSize = 24.sp,
        lineHeight = 30.sp,
        letterSpacing = 0.4.sp
    ),
    titleLarge = TextStyle(
        fontFamily = FontFamily.Serif,
        fontWeight = FontWeight.SemiBold,
        fontSize = 19.sp,
        lineHeight = 25.sp,
        letterSpacing = 0.25.sp
    ),
    titleMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.SemiBold,
        fontSize = 15.sp,
        lineHeight = 20.sp
    ),
    bodyMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Normal,
        fontSize = 13.5.sp,
        lineHeight = 19.sp
    ),
    labelLarge = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.SemiBold,
        fontSize = 13.sp,
        letterSpacing = 0.3.sp
    ),
    labelMedium = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Medium,
        fontSize = 11.5.sp,
        letterSpacing = 0.4.sp
    )
)

@Composable
fun MinishZeldaTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = ZeldaDarkScheme,
        typography = ZeldaTypography,
        content = content
    )
}
