package com.fieldcam.timestamp

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Matrix
import android.location.Location
import android.net.Uri
import android.os.Build
import androidx.exifinterface.media.ExifInterface
import java.io.File
import java.text.SimpleDateFormat
import java.util.*

/**
 * Turns a full-resolution JPEG from the camera into the final photo: rotates it
 * upright, optionally mirrors it (front camera), burns in the watermark with the
 * same renderer as the live preview, writes EXIF (GPS, time, tags) and saves it.
 */
class PhotoProcessor(
    private val context: Context,
    private val renderer: TelemetryOverlayRenderer,
) {
    class Result(val uri: Uri, val originalUri: Uri?)

    fun process(
        jpeg: ByteArray, rotationDegrees: Int, mirror: Boolean, s: CameraSettings,
        name: String, time: Long, location: Location?,
    ): Result? {
        var originalUri: Uri? = null
        if (s.keepOriginal) {
            MediaOutput.create(context, s, name + "_original", "image/jpeg")?.let { out ->
                out.stream.write(jpeg); out.close(); originalUri = out.uri
            }
        }

        val opts = BitmapFactory.Options().apply { inMutable = true }
        var bmp = BitmapFactory.decodeByteArray(jpeg, 0, jpeg.size, opts) ?: return null
        if (rotationDegrees != 0 || mirror) {
            val m = Matrix()
            m.postRotate(rotationDegrees.toFloat())
            if (mirror) m.postScale(-1f, 1f)
            val rotated = Bitmap.createBitmap(bmp, 0, 0, bmp.width, bmp.height, m, true)
            if (rotated !== bmp) bmp.recycle()
            bmp = if (rotated.isMutable) rotated else rotated.copy(Bitmap.Config.ARGB_8888, true).also { rotated.recycle() }
        }

        renderer.draw(Canvas(bmp), bmp.width, bmp.height, time, s)

        val tmp = File(context.cacheDir, "capture_${System.nanoTime()}.jpg")
        try {
            tmp.outputStream().use { bmp.compress(Bitmap.CompressFormat.JPEG, 95, it) }
            bmp.recycle()
            writeExif(tmp, s, time, location)
            val out = MediaOutput.create(context, s, name, "image/jpeg") ?: return null
            tmp.inputStream().use { it.copyTo(out.stream) }
            out.close()
            return Result(out.uri, originalUri)
        } finally {
            tmp.delete()
        }
    }

    private fun writeExif(file: File, s: CameraSettings, time: Long, location: Location?) {
        val exif = ExifInterface(file)
        val dt = SimpleDateFormat("yyyy:MM:dd HH:mm:ss", Locale.US).format(Date(time))
        exif.setAttribute(ExifInterface.TAG_DATETIME, dt)
        exif.setAttribute(ExifInterface.TAG_DATETIME_ORIGINAL, dt)
        exif.setAttribute(ExifInterface.TAG_SUBSEC_TIME_ORIGINAL, String.format(Locale.US, "%03d", time % 1000))
        exif.setAttribute(ExifInterface.TAG_MAKE, Build.MANUFACTURER)
        exif.setAttribute(ExifInterface.TAG_MODEL, Build.MODEL)
        exif.setAttribute(ExifInterface.TAG_SOFTWARE, "Timestamp Camera")
        exif.setAttribute(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL.toString())
        location?.let { exif.setGpsInfo(it) }
        val description = listOfNotNull(
            s.selectedTags.takeIf { it.isNotEmpty() }?.joinToString(", ") { "#$it" },
            s.customText.takeIf { it.isNotBlank() }?.replace('\n', ' '),
            s.customLocation.takeIf { it.isNotBlank() },
        ).joinToString(" | ")
        if (description.isNotBlank()) {
            exif.setAttribute(ExifInterface.TAG_IMAGE_DESCRIPTION, description)
            exif.setAttribute(ExifInterface.TAG_USER_COMMENT, description)
        }
        exif.saveAttributes()
    }
}
