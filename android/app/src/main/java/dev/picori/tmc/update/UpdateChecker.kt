// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.update

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.provider.Settings
import androidx.core.content.FileProvider
import dev.picori.tmc.data.AuthorLinks
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.longOrNull
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL

data class TrilingualChangelog(
    val ptBr: String,
    val en: String,
    val es: String
) {
    fun forLanguage(langCode: String): String {
        val norm = langCode.lowercase()
        val chosen = when {
            norm.startsWith("pt") -> ptBr
            norm.startsWith("es") -> es
            else -> en
        }
        return chosen.ifBlank { en }.ifBlank { ptBr }.ifBlank { es }
    }
}

data class ReleaseUpdateInfo(
    val tagName: String,
    val versionCore: String,
    val releaseName: String,
    val htmlUrl: String,
    val apkName: String,
    val apkDownloadUrl: String,
    val apkSizeBytes: Long,
    val publishedAt: String,
    val isPrerelease: Boolean,
    val changelog: TrilingualChangelog
)

sealed class UpdateCheckOutcome {
    data class UpdateAvailable(val release: ReleaseUpdateInfo) : UpdateCheckOutcome()
    data class UpToDate(val currentVersion: String) : UpdateCheckOutcome()
    data class Error(val message: String) : UpdateCheckOutcome()
}

data class DownloadProgress(
    val downloadedBytes: Long,
    val totalBytes: Long
) {
    val fraction: Float
        get() = if (totalBytes > 0L) (downloadedBytes.toFloat() / totalBytes.toFloat()).coerceIn(0f, 1f) else 0f
}

/**
 * GitHub Releases Auto-Updater for Minish Cap HD-2D Android.
 *
 * - Queries `/repos/dfdx047/MinishCapHD2D/releases` (never 404s on pre-releases).
 * - Compares SemVer cleanly (`v1.2.0` vs `1.1.0-hd2d`).
 * - Parses trilingual changelogs (`PT-BR` / `EN` / `ES`, fallback `EN`) from release notes.
 * - Streams APK to `cacheDir/updates/` with progress and installs cleanly over the
 *   existing app via `FileProvider` preserving 100% of saves, ROM, and settings.
 */
object UpdateChecker {

    private const val RELEASES_API_URL =
        "https://api.github.com/repos/${AuthorLinks.REPO_OWNER}/${AuthorLinks.REPO_NAME}/releases?per_page=10"
    private const val CONNECT_TIMEOUT_MS = 10_000
    private const val READ_TIMEOUT_MS = 15_000
    const val AUTO_CHECK_COOLDOWN_MS = 6L * 60L * 60L * 1000L // 6 hours

    /** Extract numeric SemVer tuple (major, minor, patch, build) from strings like `v1.2.0-hd2d`. */
    fun parseSemVer(raw: String): List<Int> {
        val cleaned = raw.trim().removePrefix("v").removePrefix("V")
        val core = cleaned.substringBefore('-').substringBefore('+')
        val parts = core.split('.').mapNotNull { it.toIntOrNull() }.toMutableList()
        while (parts.size < 3) parts.add(0)
        return parts
    }

    /** Returns >0 if candidate > current, 0 if equal, <0 if candidate < current. */
    fun compareSemVer(candidate: String, current: String): Int {
        val a = parseSemVer(candidate)
        val b = parseSemVer(current)
        val len = maxOf(a.size, b.size)
        for (i in 0 until len) {
            val av = a.getOrElse(i) { 0 }
            val bv = b.getOrElse(i) { 0 }
            if (av != bv) return av.compareTo(bv)
        }
        return 0
    }

    /**
     * Parse trilingual release notes supporting both HTML markers (`<!-- pt -->`, `<!-- en -->`, `<!-- es -->`)
     * and Markdown headings (`## PT`, `## Português`, `## EN`, `## English`, `## ES`, `## Español`).
     * Falls back gracefully to English or raw release body.
     */
    fun parseTrilingualChangelog(rawBody: String): TrilingualChangelog {
        val body = rawBody.replace("\r\n", "\n").trim()
        if (body.isEmpty()) {
            return TrilingualChangelog(ptBr = "", en = "", es = "")
        }

        // 1. Prefer explicit HTML comment markers if present: <!-- pt --> ... <!-- en --> ... <!-- es -->
        val markerRegex = Regex(
            """<!--\s*(pt(?:-?br)?|en|es)\s*-->""",
            setOf(RegexOption.IGNORE_CASE)
        )
        val markerMatches = markerRegex.findAll(body).toList()
        if (markerMatches.isNotEmpty()) {
            var pt = ""
            var en = ""
            var es = ""
            for (i in markerMatches.indices) {
                val m = markerMatches[i]
                val tag = m.groupValues[1].lowercase()
                val start = m.range.last + 1
                val end = if (i + 1 < markerMatches.size) markerMatches[i + 1].range.first else body.length
                val slice = body.substring(start, end)
                    .replace(Regex("""<!--\s*/?(?:pt(?:-?br)?|en|es|end)\s*-->""", RegexOption.IGNORE_CASE), "")
                    .trim()
                when {
                    tag.startsWith("pt") -> pt = slice
                    tag.startsWith("es") -> es = slice
                    else -> en = slice
                }
            }
            val fallback = en.ifBlank { pt }.ifBlank { es }.ifBlank { body }
            return TrilingualChangelog(
                ptBr = pt.ifBlank { fallback },
                en = en.ifBlank { fallback },
                es = es.ifBlank { fallback }
            )
        }

        // 2. Fall back to Markdown language headings: ## PT / ## Português / ## EN / ## English / ## ES / ## Español
        val headingRegex = Regex(
            """(?m)^#{1,3}\s+.*?(?:\b(PT(?:-BR)?|Portugu[eê]s|EN|English|ES|Espa[nñ]ol)\b).*$""",
            RegexOption.IGNORE_CASE
        )
        val headingMatches = headingRegex.findAll(body).toList()
        if (headingMatches.isNotEmpty()) {
            var pt = ""
            var en = ""
            var es = ""
            for (i in headingMatches.indices) {
                val m = headingMatches[i]
                val token = m.groupValues[1].lowercase()
                val start = m.range.last + 1
                val end = if (i + 1 < headingMatches.size) headingMatches[i + 1].range.first else body.length
                val slice = body.substring(start, end).trim()
                when {
                    token.startsWith("pt") || token.startsWith("portug") -> pt = slice
                    token.startsWith("es") || token.startsWith("espa") -> es = slice
                    else -> en = slice
                }
            }
            val fallback = en.ifBlank { pt }.ifBlank { es }.ifBlank { body }
            return TrilingualChangelog(
                ptBr = pt.ifBlank { fallback },
                en = en.ifBlank { fallback },
                es = es.ifBlank { fallback }
            )
        }

        // 3. Single-language fallback
        return TrilingualChangelog(ptBr = body, en = body, es = body)
    }

    /** Parse GitHub `/releases` JSON array and select the newest non-draft release containing an `.apk` asset. */
    fun parseLatestReleaseFromJson(jsonText: String): ReleaseUpdateInfo? {
        val arr = Json.parseToJsonElement(jsonText).jsonArray
        var best: ReleaseUpdateInfo? = null
        for (el in arr) {
            val obj = el.jsonObject
            if (obj["draft"]?.jsonPrimitive?.booleanOrNull == true) continue
            val tagName = obj["tag_name"]?.jsonPrimitive?.content?.trim().orEmpty()
            if (tagName.isEmpty()) continue

            val assets = obj["assets"]?.jsonArray ?: continue
            var apkUrl = ""
            var apkName = ""
            var apkSize = 0L
            for (assetEl in assets) {
                val asset = assetEl.jsonObject
                val name = asset["name"]?.jsonPrimitive?.content.orEmpty()
                if (name.lowercase().endsWith(".apk")) {
                    apkName = name
                    apkUrl = asset["browser_download_url"]?.jsonPrimitive?.content.orEmpty()
                    apkSize = asset["size"]?.jsonPrimitive?.longOrNull ?: 0L
                    if (name.lowercase().contains("arm64")) break
                }
            }
            if (apkUrl.isEmpty()) continue

            val releaseName = obj["name"]?.jsonPrimitive?.content.orEmpty().ifBlank { tagName }
            val htmlUrl = obj["html_url"]?.jsonPrimitive?.content.orEmpty().ifBlank { AuthorLinks.GITHUB_URL }
            val publishedAt = obj["published_at"]?.jsonPrimitive?.content.orEmpty()
            val isPrerelease = obj["prerelease"]?.jsonPrimitive?.booleanOrNull == true
            val body = obj["body"]?.jsonPrimitive?.content.orEmpty()

            val info = ReleaseUpdateInfo(
                tagName = tagName,
                versionCore = tagName.removePrefix("v").removePrefix("V"),
                releaseName = releaseName,
                htmlUrl = htmlUrl,
                apkName = apkName,
                apkDownloadUrl = apkUrl,
                apkSizeBytes = apkSize,
                publishedAt = publishedAt,
                isPrerelease = isPrerelease,
                changelog = parseTrilingualChangelog(body)
            )
            if (best == null || compareSemVer(info.tagName, best.tagName) > 0) {
                best = info
            }
        }
        return best
    }

    suspend fun checkForUpdates(currentVersionName: String): UpdateCheckOutcome = withContext(Dispatchers.IO) {
        try {
            val conn = (URL(RELEASES_API_URL).openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = CONNECT_TIMEOUT_MS
                readTimeout = READ_TIMEOUT_MS
                setRequestProperty("Accept", "application/vnd.github+json")
                setRequestProperty("User-Agent", "MinishCapHD2D-Android/$currentVersionName")
            }
            val code = conn.responseCode
            if (code !in 200..299) {
                conn.disconnect()
                return@withContext UpdateCheckOutcome.Error("HTTP $code")
            }
            val body = conn.inputStream.bufferedReader(Charsets.UTF_8).use { it.readText() }
            conn.disconnect()

            val latest = parseLatestReleaseFromJson(body)
                ?: return@withContext UpdateCheckOutcome.UpToDate(currentVersionName)

            if (compareSemVer(latest.tagName, currentVersionName) > 0) {
                UpdateCheckOutcome.UpdateAvailable(latest)
            } else {
                UpdateCheckOutcome.UpToDate(currentVersionName)
            }
        } catch (t: Throwable) {
            UpdateCheckOutcome.Error(t.message ?: t.javaClass.simpleName)
        }
    }

    suspend fun downloadApk(
        context: Context,
        release: ReleaseUpdateInfo,
        onProgress: (DownloadProgress) -> Unit
    ): Result<File> = withContext(Dispatchers.IO) {
        try {
            val dir = File(context.cacheDir, "updates").apply { mkdirs() }
            // Clean up older cached APKs before saving the new one
            dir.listFiles()?.forEach { old -> if (old.isFile) old.delete() }

            val safeTag = release.tagName.replace(Regex("[^A-Za-z0-9._-]"), "_")
            val target = File(dir, "MinishCapHD2D-$safeTag.apk")
            val tmp = File(dir, "MinishCapHD2D-$safeTag.apk.part")

            var currentUrl = release.apkDownloadUrl
            var redirects = 0
            var conn: HttpURLConnection
            while (true) {
                conn = (URL(currentUrl).openConnection() as HttpURLConnection).apply {
                    instanceFollowRedirects = false
                    connectTimeout = CONNECT_TIMEOUT_MS
                    readTimeout = 30_000
                    setRequestProperty("User-Agent", "MinishCapHD2D-Android")
                }
                val status = conn.responseCode
                if (status in 300..399 && redirects < 5) {
                    val loc = conn.getHeaderField("Location")
                    conn.disconnect()
                    if (loc.isNullOrBlank()) throw IllegalStateException("Empty redirect")
                    currentUrl = loc
                    redirects++
                } else {
                    break
                }
            }

            if (conn.responseCode !in 200..299) {
                val errCode = conn.responseCode
                conn.disconnect()
                return@withContext Result.failure(IllegalStateException("HTTP $errCode"))
            }

            val total = conn.contentLengthLong.takeIf { it > 0L } ?: release.apkSizeBytes
            var downloaded = 0L
            onProgress(DownloadProgress(0L, total))

            conn.inputStream.use { input ->
                FileOutputStream(tmp).use { out ->
                    val buf = ByteArray(32 * 1024)
                    var lastEmit = 0L
                    while (true) {
                        val n = input.read(buf)
                        if (n <= 0) break
                        out.write(buf, 0, n)
                        downloaded += n
                        val now = System.currentTimeMillis()
                        if (now - lastEmit >= 80L || downloaded == total) {
                            lastEmit = now
                            onProgress(DownloadProgress(downloaded, total))
                        }
                    }
                    out.flush()
                }
            }
            conn.disconnect()

            if (!tmp.renameTo(target)) {
                tmp.copyTo(target, overwrite = true)
                tmp.delete()
            }
            onProgress(DownloadProgress(target.length(), maxOf(total, target.length())))
            Result.success(target)
        } catch (t: Throwable) {
            Result.failure(t)
        }
    }

    fun canRequestPackageInstalls(context: Context): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            context.packageManager.canRequestPackageInstalls()
        } else {
            true
        }
    }

    fun openInstallPermissionSettings(context: Context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val intent = Intent(
                Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                Uri.parse("package:${context.packageName}")
            ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            context.startActivity(intent)
        }
    }

    fun launchApkInstaller(context: Context, apkFile: File) {
        val uri = FileProvider.getUriForFile(
            context,
            "${context.packageName}.fileprovider",
            apkFile
        )
        val intent = Intent(Intent.ACTION_VIEW).apply {
            setDataAndType(uri, "application/vnd.android.package-archive")
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        context.startActivity(intent)
    }
}
