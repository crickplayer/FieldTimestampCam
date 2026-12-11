package com.fieldcam.timestamp

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.util.AttributeSet
import android.view.View

/** Rule-of-thirds grid drawn over the visible camera image (not saved in photos). */
class GridOverlayView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.argb(140, 255, 255, 255)
        strokeWidth = resources.displayMetrics.density
    }

    /** Long side / short side of the camera image, e.g. 4/3 or 16/9. */
    var imageAspect: Float = 4f / 3f
        set(value) { field = value; invalidate() }

    override fun onDraw(canvas: Canvas) {
        val w = width.toFloat()
        val h = height.toFloat()
        if (w <= 0 || h <= 0) return
        // Fit-center content rect: image long side follows the view's long side.
        val viewAspect = maxOf(w, h) / minOf(w, h)
        val (cw, ch) = if (w < h) {
            if (viewAspect > imageAspect) w to w * imageAspect else h / imageAspect to h
        } else {
            if (viewAspect > imageAspect) h * imageAspect to h else w to w / imageAspect
        }
        val l = (w - cw) / 2f
        val t = (h - ch) / 2f
        for (i in 1..2) {
            canvas.drawLine(l + cw * i / 3f, t, l + cw * i / 3f, t + ch, paint)
            canvas.drawLine(l, t + ch * i / 3f, l + cw, t + ch * i / 3f, paint)
        }
    }
}
