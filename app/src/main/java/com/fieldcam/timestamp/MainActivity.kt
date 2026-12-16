package com.fieldcam.timestamp

import android.Manifest
import android.annotation.SuppressLint
import android.content.ContentValues
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.ActivityInfo
import android.content.pm.PackageManager
import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.ImageFormat
import android.graphics.PorterDuff
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CaptureRequest
import android.hardware.display.DisplayManager
import android.location.Location
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.media.MediaActionSound
import android.net.Uri
import android.os.*
import android.provider.MediaStore
import android.provider.Settings
import android.text.InputType
import android.util.Size
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.Surface
import android.view.View
import android.view.WindowManager
import android.widget.EditText
import android.widget.SeekBar
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.annotation.OptIn
import androidx.appcompat.app.AlertDialog
import androidx.appcompat.app.AppCompatActivity
import androidx.camera.camera2.interop.Camera2CameraControl
import androidx.camera.camera2.interop.Camera2CameraInfo
import androidx.camera.camera2.interop.CaptureRequestOptions
import androidx.camera.camera2.interop.ExperimentalCamera2Interop
import androidx.camera.core.*
import androidx.camera.core.resolutionselector.AspectRatioStrategy
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.effects.OverlayEffect
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.video.*
import androidx.camera.view.PreviewView
import androidx.constraintlayout.widget.ConstraintLayout
import androidx.constraintlayout.widget.ConstraintSet
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import android.widget.LinearLayout
import androidx.core.content.edit
import androidx.documentfile.provider.DocumentFile
import com.fieldcam.timestamp.databinding.ActivityMainBinding
import java.io.File
import java.util.*
import java.util.concurrent.Executors
import kotlin.math.abs

class MainActivity : AppCompatActivity(), SharedPreferences.OnSharedPreferenceChangeListener {

    private lateinit var binding: ActivityMainBinding
    @Volatile private var settings = CameraSettings()
    @Volatile private var logoBitmap: Bitmap? = null
    private val telemetry = TelemetryState()
    private val tiles = MapTileCache()
    private lateinit var sensors: SensorLocationManager
    private lateinit var renderer: TelemetryOverlayRenderer
    private lateinit var photoProcessor: PhotoProcessor

    private var cameraProvider: ProcessCameraProvider? = null
    private var camera: Camera? = null
    private var imageCapture: ImageCapture? = null
    private var videoCapture: VideoCapture<Recorder>? = null
    private var overlayEffect: OverlayEffect? = null
    private var activeRecording: Recording? = null
    private var recordingFd: ParcelFileDescriptor? = null
    private var recordingHasAudio = false
    private var recordingStartedAt = 0L
    private var segmentRestart = false
    private var lensFacing = CameraSelector.LENS_FACING_BACK
    private var flashMode = 0 // 0 off, 1 auto, 2 on, 3 torch
    private var batterySaverOn = false
    private var screenLocked = false
    private var lastSavedUri: Uri? = null
    private var countdownActive = false
    private var intervalRunning = false
    private var intervalCount = 0
    private var btMicActive = false
    private var pendingRebind = false
    private var safeInsets = androidx.core.graphics.Insets.NONE
    private var lastLayoutKey = ""

    /** Set by the tag dialog so it refreshes after a .txt import. */
    var onTagsImported: (() -> Unit)? = null

    private val cameraExecutor = Executors.newSingleThreadExecutor()
    private val processExecutor = Executors.newSingleThreadExecutor()
    private val drawThread = HandlerThread("overlay-draw").apply { start() }
    private val drawHandler = Handler(drawThread.looper)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val shutterSound = MediaActionSound()

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { onPermissionsResult() }

    private val logoPicker = registerForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) importLogo(uri)
    }

    private val folderPicker = registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri != null) {
            runCatching {
                contentResolver.takePersistableUriPermission(uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION)
            }
            CameraSettings.prefs(this).edit { putString("save_folder_uri", uri.toString()) }
            Toast.makeText(this, "Saving to " + MediaOutput.folderLabel(this, settings), Toast.LENGTH_SHORT).show()
        }
    }

    private val tagFilePicker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            val text = runCatching { contentResolver.openInputStream(uri)?.bufferedReader()?.use { it.readText() } }.getOrNull()
            if (text != null) { Dialogs.addImportedTags(this, text); onTagsImported?.invoke() }
        }
    }

    // ------------------------------------------------------------ lifecycle

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)
        // Draw edge-to-edge (forced on Android 15+) and keep controls clear of
        // the status bar, navigation bar and camera cutouts ourselves.
        WindowCompat.setDecorFitsSystemWindows(window, false)
        ViewCompat.setOnApplyWindowInsetsListener(binding.root) { _, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            if (bars != safeInsets) {
                safeInsets = bars
                binding.root.post { applyAdaptiveLayout() }
            }
            insets
        }
        binding.root.addOnLayoutChangeListener { _, l, t, r, b, ol, ot, orr, ob ->
            if (r - l != orr - ol || b - t != ob - ot) binding.root.post { applyAdaptiveLayout() }
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        settings = CameraSettings.load(this)
        CameraSettings.prefs(this).registerOnSharedPreferenceChangeListener(this)
        loadLogo()
        applyOrientationSetting()

        renderer = TelemetryOverlayRenderer(telemetry, tiles, { settings }, { logoBitmap })
        photoProcessor = PhotoProcessor(this, TelemetryOverlayRenderer(telemetry, tiles, { settings }, { logoBitmap }))
        sensors = SensorLocationManager(this, telemetry)
        shutterSound.load(MediaActionSound.SHUTTER_CLICK)

        setupUi()
        applyUiSettings()
        (getSystemService(DISPLAY_SERVICE) as DisplayManager).registerDisplayListener(displayListener, mainHandler)

        val needed = mutableListOf(Manifest.permission.CAMERA, Manifest.permission.RECORD_AUDIO,
            Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
        if (Build.VERSION.SDK_INT <= Build.VERSION_CODES.P) needed += Manifest.permission.WRITE_EXTERNAL_STORAGE
        if (needed.all { granted(it) }) onPermissionsResult() else permissionLauncher.launch(needed.toTypedArray())
    }

    override fun onResume() {
        super.onResume()
        if (granted(Manifest.permission.ACCESS_FINE_LOCATION) || granted(Manifest.permission.ACCESS_COARSE_LOCATION)) sensors.start()
        updateRotation()
    }

    override fun onPause() {
        super.onPause()
        if (activeRecording == null) sensors.stop()
        stopInterval()
    }

    override fun onDestroy() {
        super.onDestroy()
        CameraSettings.prefs(this).unregisterOnSharedPreferenceChangeListener(this)
        (getSystemService(DISPLAY_SERVICE) as DisplayManager).unregisterDisplayListener(displayListener)
        mainHandler.removeCallbacksAndMessages(null)
        activeRecording?.stop()
        stopBluetoothMic()
        sensors.shutdown()
        tiles.shutdown()
        overlayEffect?.close()
        drawThread.quitSafely()
        cameraExecutor.shutdown()
        processExecutor.shutdown()
        shutterSound.release()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        updateRotation()
        applyUiSettings()
    }

    private fun granted(p: String) = ContextCompat.checkSelfPermission(this, p) == PackageManager.PERMISSION_GRANTED

    private fun onPermissionsResult() {
        if (!granted(Manifest.permission.CAMERA)) {
            Toast.makeText(this, "Camera permission is required.", Toast.LENGTH_LONG).show()
            return
        }
        if (granted(Manifest.permission.ACCESS_FINE_LOCATION) || granted(Manifest.permission.ACCESS_COARSE_LOCATION)) {
            sensors.start()
        } else {
            Toast.makeText(this, "Location permission denied – GPS & address will not be stamped.", Toast.LENGTH_LONG).show()
        }
        startCamera()
    }

    override fun onSharedPreferenceChanged(prefs: SharedPreferences?, key: String?) {
        val old = settings
        settings = CameraSettings.load(this)
        when (key) {
            "video_quality", "aspect_ratio", "photo_resolution" ->
                if (activeRecording == null) bindCamera()
                else {
                    pendingRebind = true
                    Toast.makeText(this, "Applies after the current recording.", Toast.LENGTH_SHORT).show()
                }
            "orientation" -> applyOrientationSetting()
            "record_audio" -> activeRecording?.let { if (recordingHasAudio) it.mute(!settings.recordAudio) }
            "show_logo" -> if (settings.showLogo && logoBitmap == null) pickLogo()
            "white_balance", "color_effect" -> applyCameraOptions(showErrors = true)
            "interval" -> if (settings.intervalSeconds == 0) stopInterval()
        }
        if (old.batterySaverBrightness != settings.batterySaverBrightness && batterySaverOn) applyBatterySaver(true)
        applyUiSettings()
    }

    /** Re-reads everything after "Restore defaults". */
    fun reloadAllSettings() {
        settings = CameraSettings.load(this)
        applyOrientationSetting()
        applyUiSettings()
        if (activeRecording == null) bindCamera()
    }

    // ------------------------------------------------------------------- UI

    @SuppressLint("ClickableViewAccessibility")
    private fun setupUi() {
        binding.previewView.scaleType = PreviewView.ScaleType.FIT_CENTER
        binding.btnCapturePhoto.setOnClickListener { onShutterPressed() }
        binding.btnRecordVideo.setOnClickListener { toggleRecording() }
        binding.btnSwitchCamera.setOnClickListener { switchCamera() }
        binding.btnSettings.setOnClickListener { openSettings() }
        binding.btnLocation.setOnClickListener { showLocationPicker() }
        binding.btnBattery.setOnClickListener { applyBatterySaver(!batterySaverOn) }
        binding.btnMic.setOnClickListener {
            CameraSettings.prefs(this).edit { putBoolean("record_audio", !settings.recordAudio) }
        }
        binding.btnFlash.setOnClickListener {
            flashMode = (flashMode + 1) % 4
            applyFlash()
            applyUiSettings()
        }
        binding.btnTimer.setOnClickListener {
            val steps = listOf(0, 3, 5, 10)
            val next = steps[(steps.indexOf(settings.timerSeconds) + 1) % steps.size]
            CameraSettings.prefs(this).edit { putString("timer", next.toString()) }
        }
        binding.btnCustomText.setOnClickListener { Dialogs.showCustomText(this) }
        binding.btnTag.setOnClickListener { Dialogs.showTags(this) }
        binding.btnLock.setOnClickListener { setScreenLocked(true) }
        binding.btnGallery.setOnClickListener {
            val uri = lastSavedUri ?: return@setOnClickListener Toast.makeText(this, "Nothing captured yet", Toast.LENGTH_SHORT).show()
            runCatching {
                startActivity(Intent(Intent.ACTION_VIEW, uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION))
            }
        }

        val scaleDetector = ScaleGestureDetector(this, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
            override fun onScale(detector: ScaleGestureDetector): Boolean {
                val z = camera?.cameraInfo?.zoomState?.value?.zoomRatio ?: 1f
                camera?.cameraControl?.setZoomRatio(z * detector.scaleFactor)
                return true
            }
        })
        val tapDetector = GestureDetector(this, object : GestureDetector.SimpleOnGestureListener() {
            override fun onDoubleTap(e: MotionEvent): Boolean { applyBatterySaver(!batterySaverOn); return true }
            override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
                if (batterySaverOn) return true
                if (settings.touchToCapture) { onShutterPressed(); return true }
                val point = binding.previewView.meteringPointFactory.createPoint(e.x, e.y)
                camera?.cameraControl?.startFocusAndMetering(FocusMeteringAction.Builder(point).build())
                return true
            }
            override fun onFling(e1: MotionEvent?, e2: MotionEvent, vx: Float, vy: Float): Boolean {
                if (!settings.easyToggleCameras || e1 == null || scaleDetector.isInProgress) return false
                val dx = e2.x - e1.x
                if (abs(dx) > binding.root.width * 0.25f && abs(dx) > abs(e2.y - e1.y) * 2) { switchCamera(); return true }
                return false
            }
        })
        binding.previewView.setOnTouchListener { _, ev ->
            scaleDetector.onTouchEvent(ev); if (ev.pointerCount == 1) tapDetector.onTouchEvent(ev); true
        }
        binding.dimOverlay.setOnTouchListener { _, ev -> tapDetector.onTouchEvent(ev); true }

        val lockDetector = GestureDetector(this, object : GestureDetector.SimpleOnGestureListener() {
            override fun onDown(e: MotionEvent) = true
            override fun onLongPress(e: MotionEvent) = setScreenLocked(false)
        })
        binding.lockOverlay.setOnTouchListener { _, ev -> lockDetector.onTouchEvent(ev); true }

        binding.zoomSlider.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(sb: SeekBar?, progress: Int, fromUser: Boolean) {
                if (fromUser) camera?.cameraControl?.setLinearZoom(progress / 100f)
            }
            override fun onStartTrackingTouch(sb: SeekBar?) = Unit
            override fun onStopTrackingTouch(sb: SeekBar?) = Unit
        })
    }

    /** Updates button labels and the visibility of optional on-screen controls. */
    private fun applyUiSettings() {
        val s = settings
        binding.btnFlash.text = when (flashMode) { 1 -> "⚡ Auto"; 2 -> "⚡ On"; 3 -> "🔦 Torch"; else -> "⚡ Off" }
        binding.btnMic.text = if (s.recordAudio) "🎤 On" else "🔇 Off"
        binding.btnBattery.text = if (batterySaverOn) "🔋 On" else "🔋"
        binding.btnTimer.text = if (s.timerSeconds > 0) "⏲ ${s.timerSeconds}s" else "⏲ Off"
        binding.btnTimer.visibility = if (s.btnTimer) View.VISIBLE else View.GONE
        binding.btnCustomText.visibility = if (s.btnCustomText) View.VISIBLE else View.GONE
        binding.btnTag.visibility = if (s.btnTag) View.VISIBLE else View.GONE
        binding.btnTag.text = if (s.selectedTags.isEmpty()) "🏷 Tag" else "🏷 " + s.selectedTags.joinToString(" ").take(18)
        binding.btnLock.visibility = if (s.btnLock) View.VISIBLE else View.GONE
        binding.zoomSlider.visibility = if (s.alwaysShowZoom) View.VISIBLE else View.GONE
        applyAdaptiveLayout()
        binding.gridOverlay.visibility = if (s.showGrid) View.VISIBLE else View.GONE
        binding.gridOverlay.imageAspect = if (s.aspectRatio == "16:9") 16f / 9f else 4f / 3f
        binding.btnCapturePhoto.contentDescription = if (s.intervalSeconds > 0) "Start interval shooting" else "Take photo"
        updateStatusLine()
    }

    private fun updateStatusLine() {
        val parts = mutableListOf<String>()
        if (activeRecording != null) {
            val secs = (SystemClock.elapsedRealtime() - recordingStartedAt) / 1000
            parts += String.format(Locale.US, "● REC %02d:%02d:%02d", secs / 3600, (secs / 60) % 60, secs % 60)
        }
        if (intervalRunning) parts += "⏱ Every ${settings.intervalSeconds}s · $intervalCount photos"
        binding.recTimer.text = parts.joinToString("   ")
        binding.recTimer.visibility = if (parts.isEmpty()) View.INVISIBLE else View.VISIBLE
    }

    private val statusTicker = object : Runnable {
        override fun run() {
            updateStatusLine()
            if (activeRecording != null || intervalRunning) mainHandler.postDelayed(this, 500)
        }
    }

    private fun dp(v: Float) = (v * resources.displayMetrics.density).toInt()

    /**
     * Places the camera image, top bar, zoom slider and shutter panel so that
     * none of them overlap, for whatever window size, orientation, notch and
     * navigation bar the phone has. Portrait-shaped windows (including square
     * foldable screens) get the controls below the image; landscape windows get
     * them in a column on the right.
     */
    private fun applyAdaptiveLayout() {
        val root = binding.root as ConstraintLayout
        val w = root.width
        val h = root.height
        if (w == 0 || h == 0) return
        val ins = safeInsets
        val landscape = w > h
        val key = "$w:$h:$ins:${settings.alwaysShowZoom}"
        if (key == lastLayoutKey) return
        lastLayoutKey = key

        // Scale controls with the screen: compact phones shrink, tablets grow.
        val shortDp = minOf(w, h) / resources.displayMetrics.density
        val k = (shortDp / 400f).coerceIn(0.75f, 1.3f)
        fun size(v: View, d: Float) { v.layoutParams = v.layoutParams.apply { width = dp(d * k); height = dp(d * k) } }
        size(binding.btnGallery, 50f)
        size(binding.btnSwitchCamera, 50f)
        size(binding.btnCapturePhoto, 74f)
        size(binding.btnRecordVideo, 62f)
        val gap = dp(if (landscape) 18f * k else 24f * k)
        listOf(binding.btnCapturePhoto, binding.btnRecordVideo, binding.btnSwitchCamera).forEach { v ->
            (v.layoutParams as LinearLayout.LayoutParams).apply {
                setMargins(if (landscape) 0 else gap, if (landscape) gap else 0, 0, 0)
                v.layoutParams = this
            }
        }
        binding.controlsBar.orientation = if (landscape) LinearLayout.VERTICAL else LinearLayout.HORIZONTAL
        binding.controlsBar.setPadding(dp(8f), dp(8f), dp(8f), dp(8f))
        binding.recTimer.maxWidth = if (landscape) dp(140f) else w - dp(32f)
        binding.lockOverlay.setPadding(0, ins.top, 0, 0)

        val set = ConstraintSet()
        set.clone(root)
        val P = ConstraintSet.PARENT_ID
        val ids = listOf(binding.cameraArea.id, binding.topBar.id, binding.zoomSlider.id, binding.controlPanel.id)
        ids.forEach { set.clear(it) }

        // Top bar: below the status bar / cutout, scrolls sideways if too wide.
        set.constrainWidth(binding.topBar.id, ConstraintSet.WRAP_CONTENT)
        set.constrainHeight(binding.topBar.id, ConstraintSet.WRAP_CONTENT)
        set.constrainedWidth(binding.topBar.id, true)
        set.connect(binding.topBar.id, ConstraintSet.TOP, P, ConstraintSet.TOP, ins.top + dp(6f))
        set.connect(binding.topBar.id, ConstraintSet.START, P, ConstraintSet.START, ins.left + dp(4f))

        set.constrainHeight(binding.zoomSlider.id, ConstraintSet.WRAP_CONTENT)
        set.constrainWidth(binding.zoomSlider.id, minOf(dp(300f), (if (landscape) w / 2 else w - dp(48f))))

        if (!landscape) {
            set.connect(binding.topBar.id, ConstraintSet.END, P, ConstraintSet.END, ins.right + dp(4f))

            set.constrainWidth(binding.controlPanel.id, ConstraintSet.MATCH_CONSTRAINT)
            set.constrainHeight(binding.controlPanel.id, ConstraintSet.WRAP_CONTENT)
            set.connect(binding.controlPanel.id, ConstraintSet.START, P, ConstraintSet.START)
            set.connect(binding.controlPanel.id, ConstraintSet.END, P, ConstraintSet.END)
            set.connect(binding.controlPanel.id, ConstraintSet.BOTTOM, P, ConstraintSet.BOTTOM)
            binding.controlPanel.setPadding(ins.left, 0, ins.right, ins.bottom)

            set.connect(binding.zoomSlider.id, ConstraintSet.BOTTOM, binding.controlPanel.id, ConstraintSet.TOP)
            set.connect(binding.zoomSlider.id, ConstraintSet.START, P, ConstraintSet.START)
            set.connect(binding.zoomSlider.id, ConstraintSet.END, P, ConstraintSet.END)

            set.constrainWidth(binding.cameraArea.id, ConstraintSet.MATCH_CONSTRAINT)
            set.constrainHeight(binding.cameraArea.id, ConstraintSet.MATCH_CONSTRAINT)
            set.connect(binding.cameraArea.id, ConstraintSet.TOP, binding.topBar.id, ConstraintSet.BOTTOM, dp(6f))
            set.connect(binding.cameraArea.id, ConstraintSet.BOTTOM, binding.zoomSlider.id, ConstraintSet.TOP)
            set.connect(binding.cameraArea.id, ConstraintSet.START, P, ConstraintSet.START, ins.left)
            set.connect(binding.cameraArea.id, ConstraintSet.END, P, ConstraintSet.END, ins.right)
        } else {
            set.constrainWidth(binding.controlPanel.id, ConstraintSet.WRAP_CONTENT)
            set.constrainHeight(binding.controlPanel.id, ConstraintSet.MATCH_CONSTRAINT)
            set.connect(binding.controlPanel.id, ConstraintSet.TOP, P, ConstraintSet.TOP)
            set.connect(binding.controlPanel.id, ConstraintSet.BOTTOM, P, ConstraintSet.BOTTOM)
            set.connect(binding.controlPanel.id, ConstraintSet.END, P, ConstraintSet.END)
            binding.controlPanel.setPadding(dp(4f), ins.top, ins.right + dp(4f), ins.bottom)

            set.connect(binding.topBar.id, ConstraintSet.END, binding.controlPanel.id, ConstraintSet.START, dp(4f))

            set.connect(binding.zoomSlider.id, ConstraintSet.BOTTOM, P, ConstraintSet.BOTTOM, ins.bottom)
            set.connect(binding.zoomSlider.id, ConstraintSet.START, P, ConstraintSet.START, ins.left)
            set.connect(binding.zoomSlider.id, ConstraintSet.END, binding.controlPanel.id, ConstraintSet.START)

            set.constrainWidth(binding.cameraArea.id, ConstraintSet.MATCH_CONSTRAINT)
            set.constrainHeight(binding.cameraArea.id, ConstraintSet.MATCH_CONSTRAINT)
            set.connect(binding.cameraArea.id, ConstraintSet.TOP, binding.topBar.id, ConstraintSet.BOTTOM, dp(4f))
            if (settings.alwaysShowZoom) set.connect(binding.cameraArea.id, ConstraintSet.BOTTOM, binding.zoomSlider.id, ConstraintSet.TOP)
            else set.connect(binding.cameraArea.id, ConstraintSet.BOTTOM, P, ConstraintSet.BOTTOM, ins.bottom)
            set.connect(binding.cameraArea.id, ConstraintSet.START, P, ConstraintSet.START, ins.left)
            set.connect(binding.cameraArea.id, ConstraintSet.END, binding.controlPanel.id, ConstraintSet.START)
        }
        set.setVisibility(binding.zoomSlider.id, if (settings.alwaysShowZoom) View.VISIBLE else View.GONE)
        set.applyTo(root)
    }

    private fun applyOrientationSetting() {
        requestedOrientation = when (settings.orientation) {
            "portrait" -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
            "landscape" -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            else -> ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
        }
    }

    private fun applyBatterySaver(on: Boolean) {
        batterySaverOn = on
        val lp = window.attributes
        if (on) {
            val pct = settings.batterySaverBrightness.coerceIn(0, 100) / 100f
            val system = runCatching {
                Settings.System.getInt(contentResolver, Settings.System.SCREEN_BRIGHTNESS) / 255f
            }.getOrDefault(0.5f)
            lp.screenBrightness = (system * pct).coerceIn(0.01f, 1f)
            binding.dimOverlay.visibility = View.VISIBLE
            binding.dimOverlay.setBackgroundColor(Color.argb(((1f - pct) * 235).toInt(), 0, 0, 0))
            binding.dimHint.visibility = View.VISIBLE
            mainHandler.postDelayed({ binding.dimHint.visibility = View.GONE }, 2500)
        } else {
            lp.screenBrightness = WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE
            binding.dimOverlay.visibility = View.GONE
            binding.dimHint.visibility = View.GONE
        }
        window.attributes = lp
        applyUiSettings()
    }

    private fun setScreenLocked(locked: Boolean) {
        screenLocked = locked
        binding.lockOverlay.visibility = if (locked) View.VISIBLE else View.GONE
        if (locked) Toast.makeText(this, "Screen locked – long-press to unlock", Toast.LENGTH_SHORT).show()
    }

    fun openSettings() {
        if (supportFragmentManager.findFragmentByTag("settings") == null) {
            SettingsSheet().show(supportFragmentManager, "settings")
        }
    }

    fun pickFolder() = runCatching { folderPicker.launch(null) }.onFailure {
        Toast.makeText(this, "No folder picker available", Toast.LENGTH_SHORT).show()
    }

    fun importTags() = runCatching { tagFilePicker.launch(arrayOf("text/*")) }

    // --------------------------------------------------------------- camera

    private val displayListener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) = Unit
        override fun onDisplayRemoved(id: Int) = Unit
        override fun onDisplayChanged(id: Int) = updateRotation()
    }

    @Suppress("DEPRECATION")
    private fun displayRotation(): Int = runCatching {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) display?.rotation ?: Surface.ROTATION_0
        else windowManager.defaultDisplay.rotation
    }.getOrElse { runCatching { windowManager.defaultDisplay.rotation }.getOrDefault(Surface.ROTATION_0) }

    private fun updateRotation() {
        val rot = displayRotation()
        sensors.displayRotationDeg = rot * 90
        imageCapture?.targetRotation = rot
        if (activeRecording == null) videoCapture?.targetRotation = rot
    }

    private fun startCamera() {
        val future = ProcessCameraProvider.getInstance(this)
        future.addListener({
            cameraProvider = future.get()
            bindCamera()
        }, ContextCompat.getMainExecutor(this))
    }

    private fun switchCamera() {
        lensFacing = if (lensFacing == CameraSelector.LENS_FACING_BACK)
            CameraSelector.LENS_FACING_FRONT else CameraSelector.LENS_FACING_BACK
        bindCamera()
    }

    private fun parseSize(s: String): Size? {
        val p = s.split('x')
        return if (p.size == 2) Size(p[0].toIntOrNull() ?: return null, p[1].toIntOrNull() ?: return null) else null
    }

    private fun bindCamera() {
        val provider = cameraProvider ?: return
        val rotation = displayRotation()
        val aspect = if (settings.aspectRatio == "16:9") AspectRatio.RATIO_16_9 else AspectRatio.RATIO_4_3
        val aspectStrategy = AspectRatioStrategy(aspect, AspectRatioStrategy.FALLBACK_RULE_AUTO)
        val streamResolution = ResolutionSelector.Builder().setAspectRatioStrategy(aspectStrategy).build()

        val preview = Preview.Builder().setResolutionSelector(streamResolution).setTargetRotation(rotation).build()
        preview.surfaceProvider = binding.previewView.surfaceProvider

        // Full-resolution photo stream; the watermark is drawn onto it afterwards.
        val photoSize = parseSize(settings.photoResolution)
        val photoSelector = if (photoSize != null) {
            val ratio = maxOf(photoSize.width, photoSize.height).toFloat() / minOf(photoSize.width, photoSize.height)
            ResolutionSelector.Builder()
                .setAspectRatioStrategy(AspectRatioStrategy(
                    if (abs(ratio - 16f / 9f) < abs(ratio - 4f / 3f)) AspectRatio.RATIO_16_9 else AspectRatio.RATIO_4_3,
                    AspectRatioStrategy.FALLBACK_RULE_AUTO))
                .setResolutionStrategy(ResolutionStrategy(photoSize, ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER))
                .build()
        } else {
            ResolutionSelector.Builder().setAspectRatioStrategy(aspectStrategy)
                .setResolutionStrategy(ResolutionStrategy.HIGHEST_AVAILABLE_STRATEGY).build()
        }
        imageCapture = ImageCapture.Builder()
            .setCaptureMode(ImageCapture.CAPTURE_MODE_MINIMIZE_LATENCY)
            .setResolutionSelector(photoSelector)
            .setTargetRotation(rotation)
            .build()

        // Keep the same VideoCapture while a (persistent) recording runs, so the
        // camera can be switched and effects changed without stopping the video.
        if (videoCapture == null || activeRecording == null) {
            val quality = when (settings.videoQuality) {
                "UHD" -> Quality.UHD; "HD" -> Quality.HD; "SD" -> Quality.SD; else -> Quality.FHD
            }
            val recorder = Recorder.Builder()
                .setQualitySelector(QualitySelector.from(quality, FallbackStrategy.lowerQualityOrHigherThan(Quality.SD)))
                .setAspectRatio(aspect)
                .build()
            videoCapture = VideoCapture.Builder(recorder).setTargetRotation(rotation).build()
        }

        overlayEffect?.close()
        val effect = OverlayEffect(CameraEffect.PREVIEW or CameraEffect.VIDEO_CAPTURE, 0, drawHandler) { it.printStackTrace() }
        effect.setOnDrawListener { frame ->
            val c = frame.overlayCanvas
            c.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR)
            val crop = frame.cropRect
            val cw = crop.width().toFloat()
            val ch = crop.height().toFloat()
            val rot = frame.rotationDegrees
            val upW = if (rot % 180 == 0) cw else ch
            val upH = if (rot % 180 == 0) ch else cw
            c.save()
            c.translate(crop.left.toFloat(), crop.top.toFloat())
            when (rot) {
                90 -> { c.translate(0f, ch); c.rotate(270f) }
                180 -> { c.translate(cw, ch); c.rotate(180f) }
                270 -> { c.translate(cw, 0f); c.rotate(90f) }
            }
            if (frame.isMirroring) c.scale(-1f, 1f, upW / 2f, 0f)
            try {
                renderer.draw(c, upW.toInt(), upH.toInt())
            } catch (t: Throwable) {
                t.printStackTrace()
            }
            c.restore()
            true
        }
        overlayEffect = effect

        val group = UseCaseGroup.Builder()
            .addUseCase(preview)
            .addUseCase(imageCapture!!)
            .addUseCase(videoCapture!!)
            .addEffect(effect)
            .build()

        val selector = CameraSelector.Builder().requireLensFacing(lensFacing).build()
        try {
            provider.unbindAll()
            camera = provider.bindToLifecycle(this, selector, group)
        } catch (e: Exception) {
            e.printStackTrace()
            Toast.makeText(this, "Camera error: ${e.message}", Toast.LENGTH_LONG).show()
            return
        }
        applyFlash()
        applyCameraOptions(showErrors = false)
        camera?.cameraInfo?.zoomState?.observe(this) { state ->
            binding.zoomSlider.progress = (state.linearZoom * 100).toInt()
        }
    }

    private fun applyFlash() {
        imageCapture?.flashMode = when (flashMode) {
            1 -> ImageCapture.FLASH_MODE_AUTO; 2 -> ImageCapture.FLASH_MODE_ON; else -> ImageCapture.FLASH_MODE_OFF
        }
        camera?.cameraControl?.enableTorch(flashMode == 3)
    }

    // ------------------------------------------- white balance / color effects

    @OptIn(ExperimentalCamera2Interop::class)
    private fun <T> characteristic(key: CameraCharacteristics.Key<T>): T? =
        camera?.let { runCatching { Camera2CameraInfo.from(it.cameraInfo).getCameraCharacteristic(key) }.getOrNull() }

    /** JPEG sizes of the current camera, largest first, as "WxH". */
    fun supportedPhotoSizes(): List<String> {
        val map = characteristic(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP) ?: return emptyList()
        return map.getOutputSizes(ImageFormat.JPEG).orEmpty()
            .sortedByDescending { it.width.toLong() * it.height }
            .map { "${it.width}x${it.height}" }
    }

    fun supportedWhiteBalance(): Set<String> {
        val modes = characteristic(CameraCharacteristics.CONTROL_AWB_AVAILABLE_MODES) ?: return WB_MODES.keys
        return WB_MODES.filterValues { it in modes }.keys
    }

    fun supportedColorEffects(): Set<String> {
        val modes = characteristic(CameraCharacteristics.CONTROL_AVAILABLE_EFFECTS) ?: return EFFECTS.keys
        return EFFECTS.filterValues { it in modes }.keys
    }

    @OptIn(ExperimentalCamera2Interop::class)
    private fun applyCameraOptions(showErrors: Boolean) {
        val cam = camera ?: return
        var wb = settings.whiteBalance
        var fx = settings.colorEffect
        if (wb !in supportedWhiteBalance()) {
            if (showErrors) Toast.makeText(this, "This camera does not support “$wb” white balance", Toast.LENGTH_SHORT).show()
            wb = "auto"
        }
        if (fx !in supportedColorEffects()) {
            if (showErrors) Toast.makeText(this, "This camera does not support the “$fx” color effect", Toast.LENGTH_SHORT).show()
            fx = "off"
        }
        val opts = CaptureRequestOptions.Builder()
            .setCaptureRequestOption(CaptureRequest.CONTROL_AWB_MODE, WB_MODES[wb] ?: CaptureRequest.CONTROL_AWB_MODE_AUTO)
            .setCaptureRequestOption(CaptureRequest.CONTROL_EFFECT_MODE, EFFECTS[fx] ?: CaptureRequest.CONTROL_EFFECT_MODE_OFF)
            .build()
        runCatching { Camera2CameraControl.from(cam.cameraControl).setCaptureRequestOptions(opts) }
    }

    // ---------------------------------------------------------------- photo

    private fun currentLocation(): Location? {
        val lat = telemetry.latitude ?: return null
        val lon = telemetry.longitude ?: return null
        return Location("fused").apply {
            latitude = lat; longitude = lon
            telemetry.altitudeMeters?.let { altitude = it }
            time = System.currentTimeMillis()
        }
    }

    private fun fileNameNow(time: Long, s: CameraSettings = settings): String {
        val template = MediaOutput.FILE_NAME_FORMATS.getOrElse(s.fileNameFormat) { MediaOutput.FILE_NAME_FORMATS[1] }
        return MediaOutput.fileName(template, s, telemetry, time)
    }

    private fun onShutterPressed() {
        if (countdownActive) return
        if (settings.intervalSeconds > 0) {
            if (intervalRunning) stopInterval() else withTimer { startInterval() }
            return
        }
        withTimer { capturePhoto() }
    }

    private fun withTimer(action: () -> Unit) {
        val secs = settings.timerSeconds
        if (secs <= 0 || activeRecording != null) { action(); return }
        countdownActive = true
        binding.countdown.visibility = View.VISIBLE
        for (i in secs downTo 1) {
            mainHandler.postDelayed({ binding.countdown.text = i.toString() }, (secs - i) * 1000L)
        }
        mainHandler.postDelayed({
            binding.countdown.visibility = View.GONE
            countdownActive = false
            action()
        }, secs * 1000L)
    }

    private val intervalRunnable = object : Runnable {
        override fun run() {
            if (!intervalRunning) return
            capturePhoto()
            intervalCount++
            mainHandler.postDelayed(this, settings.intervalSeconds * 1000L)
        }
    }

    private fun startInterval() {
        intervalRunning = true
        intervalCount = 0
        binding.btnCapturePhoto.text = "■"
        mainHandler.post(intervalRunnable)
        mainHandler.post(statusTicker)
    }

    private fun stopInterval() {
        if (!intervalRunning) return
        intervalRunning = false
        mainHandler.removeCallbacks(intervalRunnable)
        binding.btnCapturePhoto.text = ""
        Toast.makeText(this, "Interval shooting stopped ($intervalCount photos)", Toast.LENGTH_SHORT).show()
        updateStatusLine()
    }

    private fun capturePhoto() {
        val capture = imageCapture ?: return
        val time = System.currentTimeMillis()
        val s = settings
        val name = fileNameNow(time, s)
        val location = currentLocation()
        val mirror = s.mirrorFrontCapture && lensFacing == CameraSelector.LENS_FACING_FRONT
        val p = CameraSettings.prefs(this)
        p.edit { putInt("photo_index", s.photoIndex + 1) }

        if (s.shutterSound) shutterSound.play(MediaActionSound.SHUTTER_CLICK)
        flashScreen()
        capture.takePicture(cameraExecutor, object : ImageCapture.OnImageCapturedCallback() {
            override fun onCaptureSuccess(image: ImageProxy) {
                val rotation = image.imageInfo.rotationDegrees
                val bytes = try {
                    val buf = image.planes[0].buffer
                    ByteArray(buf.remaining()).also { buf.get(it) }
                } finally { image.close() }
                processExecutor.execute {
                    val result = try {
                        photoProcessor.process(bytes, rotation, mirror, s, name, time, location)
                    } catch (e: Throwable) {
                        e.printStackTrace(); null
                    }
                    runOnUiThread {
                        if (result == null) {
                            Toast.makeText(this@MainActivity, "Could not save photo", Toast.LENGTH_LONG).show()
                        } else {
                            lastSavedUri = result.uri
                            if (!intervalRunning) Toast.makeText(this@MainActivity, "Saved $name.jpg", Toast.LENGTH_SHORT).show()
                            if (s.emailEnabled && !intervalRunning) sendEmail(result.uri, s, time)
                        }
                    }
                }
            }
            override fun onError(exc: ImageCaptureException) {
                exc.printStackTrace()
                runOnUiThread { Toast.makeText(this@MainActivity, "Photo failed: ${exc.message}", Toast.LENGTH_LONG).show() }
            }
        })
    }

    private fun flashScreen() {
        binding.captureFlash.alpha = 0.7f
        binding.captureFlash.visibility = View.VISIBLE
        binding.captureFlash.animate().alpha(0f).setDuration(180).withEndAction {
            binding.captureFlash.visibility = View.GONE
        }.start()
    }

    // ---------------------------------------------------------------- email

    private fun sendEmail(uri: Uri, s: CameraSettings, time: Long) {
        val recipients = s.emailTo.split(Regex("[,;\\s]+")).filter { it.contains('@') }
        if (recipients.isEmpty()) {
            Toast.makeText(this, "Email: add a recipient in Settings → Send photo by email", Toast.LENGTH_LONG).show()
            return
        }
        var subject = s.emailSubject.ifBlank { "Photo" }
        if (s.emailSubjectAddInfo) {
            val addr = s.customLocation.ifBlank { telemetry.formatAddress("full") ?: telemetry.formatCoordinates(s.coordFormat) }
            val t = java.text.SimpleDateFormat(TimeFormats.PATTERNS[s.timeFormatIndex], Locale.getDefault()).format(Date(time))
            subject = "$subject – $addr – $t"
        }
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = "image/jpeg"
            putExtra(Intent.EXTRA_EMAIL, recipients.toTypedArray())
            putExtra(Intent.EXTRA_SUBJECT, subject)
            putExtra(Intent.EXTRA_TEXT, s.emailBody)
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        runCatching { startActivity(Intent.createChooser(intent, "Send photo by email")) }
            .onFailure { Toast.makeText(this, "No email app installed", Toast.LENGTH_LONG).show() }
    }

    // ---------------------------------------------------------------- video

    @SuppressLint("MissingPermission")
    private fun toggleRecording() {
        activeRecording?.let {
            segmentRestart = false
            mainHandler.removeCallbacks(segmentRunnable)
            it.stop()
            return
        }
        startRecording()
    }

    private val segmentRunnable = Runnable {
        activeRecording?.let { segmentRestart = true; it.stop() }
    }

    @OptIn(ExperimentalPersistentRecording::class)
    @SuppressLint("MissingPermission")
    private fun startRecording() {
        val vc = videoCapture ?: return
        val s = settings
        val time = System.currentTimeMillis()
        val name = fileNameNow(time, s)
        val location = currentLocation()
        CameraSettings.prefs(this).edit { putInt("photo_index", s.photoIndex + 1) }

        val output: OutputOptions = try {
            buildVideoOutput(s, name, location)
        } catch (e: Exception) {
            Toast.makeText(this, "Cannot write video: ${e.message}", Toast.LENGTH_LONG).show()
            return
        }

        var pending = when (output) {
            is MediaStoreOutputOptions -> vc.output.prepareRecording(this, output)
            is FileDescriptorOutputOptions -> vc.output.prepareRecording(this, output)
            is FileOutputOptions -> vc.output.prepareRecording(this, output)
            else -> return
        }
        recordingHasAudio = s.recordAudio && granted(Manifest.permission.RECORD_AUDIO)
        if (recordingHasAudio) pending = pending.withAudioEnabled()
        if (s.recordAudio && !recordingHasAudio) {
            Toast.makeText(this, "Microphone permission denied – recording without audio", Toast.LENGTH_SHORT).show()
        }
        if (recordingHasAudio && s.bluetoothMic) startBluetoothMic()
        if (s.shutterSound && !segmentRestart) shutterSound.play(MediaActionSound.START_VIDEO_RECORDING)

        activeRecording = pending.asPersistentRecording().start(ContextCompat.getMainExecutor(this)) { event ->
            when (event) {
                is VideoRecordEvent.Start -> {
                    recordingStartedAt = SystemClock.elapsedRealtime()
                    binding.btnRecordVideo.text = "■"
                    mainHandler.post(statusTicker)
                    if (s.videoSegmentMinutes > 0) {
                        mainHandler.postDelayed(segmentRunnable, s.videoSegmentMinutes * 60_000L)
                    }
                }
                is VideoRecordEvent.Finalize -> {
                    recordingFd?.let { runCatching { it.close() } }
                    recordingFd = null
                    activeRecording = null
                    mainHandler.removeCallbacks(segmentRunnable)
                    val ok = !event.hasError() || event.error == VideoRecordEvent.Finalize.ERROR_NONE
                    if (ok) lastSavedUri = event.outputResults.outputUri.takeIf { it != Uri.EMPTY } ?: lastSavedUri
                    if (segmentRestart && ok) {
                        segmentRestart = false
                        startRecording() // continue with the next segment
                        return@start
                    }
                    segmentRestart = false
                    stopBluetoothMic()
                    binding.btnRecordVideo.text = ""
                    if (s.shutterSound) shutterSound.play(MediaActionSound.STOP_VIDEO_RECORDING)
                    if (!ok) Toast.makeText(this, "Video error ${event.error}: ${event.cause?.message}", Toast.LENGTH_LONG).show()
                    else Toast.makeText(this, "Saved $name.mp4", Toast.LENGTH_SHORT).show()
                    updateStatusLine()
                    updateRotation()
                    if (pendingRebind && lifecycle.currentState.isAtLeast(androidx.lifecycle.Lifecycle.State.STARTED)) {
                        pendingRebind = false
                        bindCamera()
                    }
                }
            }
        }
    }

    private fun buildVideoOutput(s: CameraSettings, name: String, location: Location?): OutputOptions {
        if (s.saveFolderUri.isNotBlank()) {
            val doc = DocumentFile.fromTreeUri(this, Uri.parse(s.saveFolderUri))?.createFile("video/mp4", name)
            if (doc != null) {
                val fd = contentResolver.openFileDescriptor(doc.uri, "rw") ?: error("folder not writable")
                recordingFd = fd
                return FileDescriptorOutputOptions.Builder(fd).apply { location?.let { setLocation(it) } }.build()
            }
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, "$name.mp4")
                put(MediaStore.MediaColumns.MIME_TYPE, "video/mp4")
                put(MediaStore.Video.Media.RELATIVE_PATH, MediaOutput.videoFolder(s.saveFolderName))
            }
            return MediaStoreOutputOptions.Builder(contentResolver, StorageHelper.videoCollection(this, s.saveToSdCard))
                .setContentValues(values).apply { location?.let { setLocation(it) } }.build()
        }
        val file = MediaOutput.legacyFile(s, name, "mp4", true)
        return FileOutputOptions.Builder(file).apply { location?.let { setLocation(it) } }.build()
    }

    // ------------------------------------------------------- bluetooth mic

    @Suppress("DEPRECATION")
    private fun startBluetoothMic() {
        val am = getSystemService(AUDIO_SERVICE) as AudioManager
        runCatching {
            am.mode = AudioManager.MODE_IN_COMMUNICATION
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                val dev = am.availableCommunicationDevices.firstOrNull { it.type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO }
                if (dev == null || !am.setCommunicationDevice(dev)) {
                    Toast.makeText(this, "No Bluetooth microphone connected – using phone mic", Toast.LENGTH_SHORT).show()
                }
            } else {
                am.startBluetoothSco()
                am.isBluetoothScoOn = true
            }
            btMicActive = true
        }
    }

    @Suppress("DEPRECATION")
    private fun stopBluetoothMic() {
        if (!btMicActive) return
        btMicActive = false
        val am = getSystemService(AUDIO_SERVICE) as AudioManager
        runCatching {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) am.clearCommunicationDevice()
            else { am.isBluetoothScoOn = false; am.stopBluetoothSco() }
            am.mode = AudioManager.MODE_NORMAL
        }
    }

    // ------------------------------------------------------------- location

    fun showLocationPicker() {
        val fixed = listOf("📡 Automatic address (from GPS)", "✏️ Type a custom location / text…")
        var nearby: List<android.location.Address> = emptyList()
        val adapter = android.widget.ArrayAdapter<String>(this, android.R.layout.simple_list_item_1,
            (fixed + "⏳ Searching nearby places…").toMutableList())
        val dialog = AlertDialog.Builder(this)
            .setTitle("Location shown on camera")
            .setAdapter(adapter) { _, which ->
                val p = CameraSettings.prefs(this)
                when (which) {
                    0 -> p.edit { putString("custom_location", ""); putBoolean("show_address", true) }
                    1 -> promptCustomLocation()
                    else -> nearby.getOrNull(which - 2)?.getAddressLine(0)?.let {
                        p.edit { putString("custom_location", it); putBoolean("show_address", true) }
                    }
                }
            }
            .setNegativeButton("Cancel", null)
            .show()
        sensors.nearbyAddresses { list ->
            runOnUiThread {
                if (!dialog.isShowing) return@runOnUiThread
                nearby = list
                adapter.clear()
                adapter.addAll(fixed)
                if (list.isEmpty()) adapter.add("(No nearby places yet – waiting for GPS / network)")
                else adapter.addAll(list.map { "📍 " + (it.getAddressLine(0) ?: "") })
                adapter.notifyDataSetChanged()
            }
        }
    }

    private fun promptCustomLocation() {
        val input = EditText(this).apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_WORDS
            setText(settings.customLocation)
            hint = "e.g. Central Park Zoo 🦁"
        }
        AlertDialog.Builder(this)
            .setTitle("Custom location")
            .setView(input)
            .setPositiveButton("OK") { _, _ ->
                CameraSettings.prefs(this).edit {
                    putString("custom_location", input.text.toString().trim())
                    putBoolean("show_address", true)
                }
            }
            .setNegativeButton("Cancel", null)
            .show()
    }

    // ----------------------------------------------------------------- logo

    fun pickLogo() = logoPicker.launch("image/*")

    private fun logoFile() = File(filesDir, "logo.png")

    private fun importLogo(uri: Uri) {
        cameraExecutor.execute {
            try {
                val bmp = contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it) } ?: return@execute
                val scale = minOf(1f, 1024f / maxOf(bmp.width, bmp.height))
                val scaled = if (scale < 1f) Bitmap.createScaledBitmap(bmp, (bmp.width * scale).toInt(), (bmp.height * scale).toInt(), true) else bmp
                logoFile().outputStream().use { scaled.compress(Bitmap.CompressFormat.PNG, 100, it) }
                logoBitmap = scaled
                runOnUiThread {
                    CameraSettings.prefs(this).edit { putBoolean("show_logo", true) }
                    Toast.makeText(this, "Logo set", Toast.LENGTH_SHORT).show()
                }
            } catch (e: Exception) {
                runOnUiThread { Toast.makeText(this, "Could not load image: ${e.message}", Toast.LENGTH_LONG).show() }
            }
        }
    }

    private fun loadLogo() {
        val f = logoFile()
        if (f.exists()) logoBitmap = BitmapFactory.decodeFile(f.absolutePath)
    }

    fun hasSdCard() = StorageHelper.sdCardVolume(this) != null

    companion object {
        val WB_MODES = linkedMapOf(
            "auto" to CaptureRequest.CONTROL_AWB_MODE_AUTO,
            "incandescent" to CaptureRequest.CONTROL_AWB_MODE_INCANDESCENT,
            "fluorescent" to CaptureRequest.CONTROL_AWB_MODE_FLUORESCENT,
            "warm-fluorescent" to CaptureRequest.CONTROL_AWB_MODE_WARM_FLUORESCENT,
            "daylight" to CaptureRequest.CONTROL_AWB_MODE_DAYLIGHT,
            "cloudy-daylight" to CaptureRequest.CONTROL_AWB_MODE_CLOUDY_DAYLIGHT,
            "twilight" to CaptureRequest.CONTROL_AWB_MODE_TWILIGHT,
            "shade" to CaptureRequest.CONTROL_AWB_MODE_SHADE,
        )
        val EFFECTS = linkedMapOf(
            "off" to CaptureRequest.CONTROL_EFFECT_MODE_OFF,
            "mono" to CaptureRequest.CONTROL_EFFECT_MODE_MONO,
            "negative" to CaptureRequest.CONTROL_EFFECT_MODE_NEGATIVE,
            "solarize" to CaptureRequest.CONTROL_EFFECT_MODE_SOLARIZE,
            "sepia" to CaptureRequest.CONTROL_EFFECT_MODE_SEPIA,
            "posterize" to CaptureRequest.CONTROL_EFFECT_MODE_POSTERIZE,
            "whiteboard" to CaptureRequest.CONTROL_EFFECT_MODE_WHITEBOARD,
            "blackboard" to CaptureRequest.CONTROL_EFFECT_MODE_BLACKBOARD,
            "aqua" to CaptureRequest.CONTROL_EFFECT_MODE_AQUA,
        )
    }
}
