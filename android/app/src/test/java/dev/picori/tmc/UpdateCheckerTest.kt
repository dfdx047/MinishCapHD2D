// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import dev.picori.tmc.update.UpdateChecker
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

class UpdateCheckerTest {

    @Test
    fun semVerComparisonHandlesPrefixAndSuffixes() {
        assertTrue(UpdateChecker.compareSemVer("v1.2.0", "1.1.0-hd2d") > 0)
        assertTrue(UpdateChecker.compareSemVer("v1.1.1", "1.1.0-hd2d") > 0)
        assertTrue(UpdateChecker.compareSemVer("v2.0.0", "1.9.9-hd2d") > 0)
        assertEquals(0, UpdateChecker.compareSemVer("v1.2.0", "1.2.0-hd2d"))
        assertTrue(UpdateChecker.compareSemVer("v1.1.0", "1.2.0-hd2d") < 0)
    }

    @Test
    fun parsesHtmlMarkerTrilingualChangelogWithEnglishFallback() {
        val body = """
            <!-- pt -->
            - Correção das flores da Vila dos Minish
            - Auto-updater integrado
            <!-- en -->
            - Fixed Minish Village giant flowers
            - Built-in auto-updater
            <!-- es -->
            - Corrección de las flores de la Aldea Minish
            - Actualizador integrado
        """.trimIndent()

        val parsed = UpdateChecker.parseTrilingualChangelog(body)
        assertTrue(parsed.forLanguage("pt-BR").contains("Vila dos Minish"))
        assertTrue(parsed.forLanguage("en").contains("Minish Village"))
        assertTrue(parsed.forLanguage("es").contains("Aldea Minish"))
        assertTrue(parsed.forLanguage("fr").contains("Minish Village")) // fallback EN
    }

    @Test
    fun parsesMarkdownHeadingTrilingualChangelog() {
        val body = """
            ## PT-BR
            - Novidades em Português

            ## EN
            - News in English

            ## ES
            - Novedades en Español
        """.trimIndent()

        val parsed = UpdateChecker.parseTrilingualChangelog(body)
        assertTrue(parsed.ptBr.contains("Português"))
        assertTrue(parsed.en.contains("English"))
        assertTrue(parsed.es.contains("Español"))
    }

    @Test
    fun parsesReleasesJsonIgnoringDraftsAndSupportingPrereleases() {
        val sampleJson = """
            [
              {
                "tag_name": "v1.3.0-draft",
                "name": "Draft",
                "draft": true,
                "prerelease": false,
                "body": "should ignore",
                "assets": [
                  { "name": "MinishCapHD2D-v1.3.0-android-arm64.apk", "browser_download_url": "https://example.com/draft.apk", "size": 1000 }
                ]
              },
              {
                "tag_name": "v1.2.0",
                "name": "Minish Cap HD-2D v1.2.0",
                "draft": false,
                "prerelease": true,
                "html_url": "https://github.com/dfdx047/MinishCapHD2D/releases/tag/v1.2.0",
                "published_at": "2026-12-25T22:00:00Z",
                "body": "<!-- pt -->PT notes<!-- en -->EN notes<!-- es -->ES notes",
                "assets": [
                  { "name": "MinishCapHD2D-v1.2.0-linux-x86_64.AppImage", "browser_download_url": "https://example.com/appimage", "size": 30000000 },
                  { "name": "MinishCapHD2D-v1.2.0-android-arm64.apk", "browser_download_url": "https://example.com/v120.apk", "size": 58000000 }
                ]
              }
            ]
        """.trimIndent()

        val rel = UpdateChecker.parseLatestReleaseFromJson(sampleJson)
        assertNotNull(rel)
        assertEquals("v1.2.0", rel!!.tagName)
        assertEquals("https://example.com/v120.apk", rel.apkDownloadUrl)
        assertEquals(58_000_000L, rel.apkSizeBytes)
        assertEquals("PT notes", rel.changelog.ptBr)
        assertEquals("EN notes", rel.changelog.en)
        assertEquals("ES notes", rel.changelog.es)
    }
}
