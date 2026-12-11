package com.fieldcam.timestamp

import android.content.ContentValues
import android.content.Context
import android.media.MediaScannerConnection
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import androidx.documentfile.provider.DocumentFile
import java.io.File
import java.io.OutputStream
import java.text.SimpleDateFormat
import java.util.*

/** File naming and where photos/videos are written (MediaStore folder, SD card or a picked folder). */
object MediaOutput {

    /** File name templates; placeholders are filled by [fileName]. */
    val FILE_NAME_FORMATS = listOf(
        "TimePhoto_{dt}", "{dt}", "{dtc}", "{dt}_{text}", "{dt}_{loc}", "{idx}_{dt}_{loc}",
        "{dt}_{uid}", "{text}_{loc}_{dt}", "{loc}_{text}_{dt}", "{text}_{dt}", "{tag}_{text}_{dt}",
        "{text}_{dt}_{tag}", "{dtu}", "{dt}_{text}_{tag}", "{text}_{idx}_{dt}", "{dt}_{tag}",
        "{tag}_{dt}", "{loc}_{dt}",
    )

    val PRESET_FOLDERS = listOf("DCIM/TimestampCamera", "Pictures/TimestampCamera", "DCIM/Camera", "Pictures/Timestamp")

    private fun clean(s: String) = s.replace(Regex("[\\\\/:*?\"<>|\\n\\r\\t#]+"), "-").trim().take(60)

    fun fileName(
        template: String, s: CameraSettings, telemetry: TelemetryState, time: Long,
        sample: Boolean = false,
    ): String {
        val d = Date(time)
        val text = if (sample) "custom-input-text" else clean(s.customText.lines().firstOrNull { it.isNotBlank() } ?: "")
        val loc = if (sample) "Manhattan" else clean(s.customLocation.ifBlank { telemetry.formatAddress(s.addressFormat) ?: "" })
        val tag = if (sample) "tag" else clean(s.selectedTags.joinToString("-"))
        val idx = if (sample) "IndexNumber" else String.format(Locale.US, "%04d", s.photoIndex)
        var name = template
            .replace("{dtc}", SimpleDateFormat("yyyyMMddHHmmss", Locale.US).format(d))
            .replace("{dtu}", SimpleDateFormat("yyyy_MM_dd_HH_mm_ss", Locale.US).format(d))
            .replace("{dt}", SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(d))
            .replace("{uid}", UUID.randomUUID().toString().replace("-", ""))
            .replace("{text}", text).replace("{loc}", loc).replace("{tag}", tag).replace("{idx}", idx)
        name = name.replace(Regex("_+"), "_").trim('_')
        return clean(s.filePrefix) + name
    }

    fun folderLabel(context: Context, s: CameraSettings): String {
        if (s.saveFolderUri.isNotBlank()) {
            val doc = runCatching { DocumentFile.fromTreeUri(context, Uri.parse(s.saveFolderUri)) }.getOrNull()
            return "Custom folder: " + (Uri.decode(Uri.parse(s.saveFolderUri).lastPathSegment ?: doc?.name ?: "?"))
        }
        val sd = if (s.saveToSdCard && StorageHelper.sdCardVolume(context) != null) "SD card/" else ""
        return sd + s.saveFolderName
    }

    /** MediaStore only accepts images under DCIM/Pictures and videos under DCIM/Movies. */
    fun videoFolder(folder: String) =
        if (folder.startsWith("Pictures/")) "Movies/" + folder.removePrefix("Pictures/") else folder

    class Created(val uri: Uri, val stream: OutputStream, private val finish: () -> Unit) {
        fun close() { runCatching { stream.close() }; finish() }
    }

    /** Creates a new file in the configured destination and opens it for writing. */
    fun create(context: Context, s: CameraSettings, name: String, mime: String): Created? {
        val ext = if (mime == "video/mp4") "mp4" else "jpg"
        val cr = context.contentResolver
        if (s.saveFolderUri.isNotBlank()) {
            val tree = DocumentFile.fromTreeUri(context, Uri.parse(s.saveFolderUri))
            val doc = tree?.createFile(mime, name)
            if (doc != null) {
                val out = cr.openOutputStream(doc.uri) ?: return null
                return Created(doc.uri, out) {}
            }
            // folder permission lost -> fall back to default folder
        }
        val isVideo = mime.startsWith("video")
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, "$name.$ext")
                put(MediaStore.MediaColumns.MIME_TYPE, mime)
                put(MediaStore.MediaColumns.RELATIVE_PATH, if (isVideo) videoFolder(s.saveFolderName) else s.saveFolderName)
                put(MediaStore.MediaColumns.IS_PENDING, 1)
            }
            val coll = if (isVideo) StorageHelper.videoCollection(context, s.saveToSdCard)
            else StorageHelper.imagesCollection(context, s.saveToSdCard)
            val uri = cr.insert(coll, values) ?: return null
            val out = cr.openOutputStream(uri) ?: return null
            return Created(uri, out) {
                cr.update(uri, ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }, null, null)
            }
        }
        val file = legacyFile(s, name, ext, isVideo)
        return Created(Uri.fromFile(file), file.outputStream()) {
            MediaScannerConnection.scanFile(context, arrayOf(file.absolutePath), arrayOf(mime), null)
        }
    }

    @Suppress("DEPRECATION")
    fun legacyFile(s: CameraSettings, name: String, ext: String, isVideo: Boolean): File {
        val folder = if (isVideo) videoFolder(s.saveFolderName) else s.saveFolderName
        val dir = File(Environment.getExternalStorageDirectory(), folder).apply { mkdirs() }
        var f = File(dir, "$name.$ext")
        var i = 1
        while (f.exists()) f = File(dir, "$name ($i).$ext").also { i++ }
        return f
    }
}
