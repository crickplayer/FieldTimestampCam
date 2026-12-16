package com.fieldcam.timestamp

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Rect
import android.view.View
import androidx.core.graphics.Insets
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import org.robolectric.shadows.ShadowLooper
import java.io.File

/** Checks that no control overlaps the camera image on different screen shapes. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34])
class AdaptiveLayoutTest {

    private fun rectOf(v: View): Rect {
        val loc = IntArray(2); v.getLocationInWindow(loc)
        return Rect(loc[0], loc[1], loc[0] + v.width, loc[1] + v.height)
    }

    private fun check(name: String) {
        val activity = Robolectric.buildActivity(MainActivity::class.java).setup().get()
        val root = activity.findViewById<View>(android.R.id.content).rootView
        val content = (activity.findViewById<View>(android.R.id.content) as android.view.ViewGroup).getChildAt(0)
        // Simulate a status bar (top) and gesture navigation bar (bottom).
        val d = activity.resources.displayMetrics.density
        val insets = WindowInsetsCompat.Builder()
            .setInsets(WindowInsetsCompat.Type.systemBars(), Insets.of(0, (32 * d).toInt(), 0, (24 * d).toInt()))
            .build()
        ViewCompat.dispatchApplyWindowInsets(content, insets)
        repeat(5) { ShadowLooper.idleMainLooper(); root.measure(
            View.MeasureSpec.makeMeasureSpec(root.width, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(root.height, View.MeasureSpec.EXACTLY)); root.layout(0, 0, root.width, root.height) }

        val cam = rectOf(activity.findViewById(R.id.cameraArea))
        val others = listOf(R.id.topBar, R.id.zoomSlider, R.id.controlPanel).map { rectOf(activity.findViewById(it)) }
        assertTrue("$name: camera area empty $cam", cam.width() > 100 && cam.height() > 100)
        for (o in others) assertFalse("$name: $o overlaps camera $cam", Rect.intersects(cam, o))
        assertTrue("$name: top bar under status bar", others[0].top >= (32 * d).toInt())
        assertTrue("$name: controls under nav bar", others[2].bottom <= root.height)

        val bmp = Bitmap.createBitmap(root.width, root.height, Bitmap.Config.ARGB_8888)
        val c = Canvas(bmp)
        root.draw(c)
        val p = android.graphics.Paint().apply { color = 0x5500FF00; style = android.graphics.Paint.Style.FILL }
        c.drawRect(cam, p) // green = camera image area
        val out = File(System.getProperty("overlay.out", "build/overlay-renders"), "layout_$name.png")
        out.parentFile!!.mkdirs(); out.outputStream().use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
    }

    @Test @Config(qualifiers = "w411dp-h915dp-port-xxhdpi") fun tallPhone() = check("tall_phone")
    @Test @Config(qualifiers = "w320dp-h570dp-port-hdpi") fun smallPhone() = check("small_phone")
    @Test @Config(qualifiers = "w880dp-h880dp-port-xhdpi") fun squareFoldable() = check("square_foldable")
    @Test @Config(qualifiers = "w915dp-h411dp-land-xxhdpi") fun landscapePhone() = check("landscape_phone")
}
