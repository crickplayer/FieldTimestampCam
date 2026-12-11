package com.fieldcam.timestamp

import android.content.SharedPreferences
import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import androidx.preference.ListPreference
import androidx.preference.Preference
import androidx.preference.PreferenceFragmentCompat
import androidx.preference.SwitchPreferenceCompat
import com.google.android.material.bottomsheet.BottomSheetBehavior
import com.google.android.material.bottomsheet.BottomSheetDialog
import com.google.android.material.bottomsheet.BottomSheetDialogFragment
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Settings shown as a bottom sheet over the live camera. Because it is a dialog
 * (the activity stays resumed), every change applies to the live watermark
 * immediately — including while a video is being recorded.
 */
class SettingsSheet : BottomSheetDialogFragment() {

    override fun onCreateView(inflater: LayoutInflater, container: ViewGroup?, savedInstanceState: Bundle?): View {
        val height = (resources.displayMetrics.heightPixels * 0.8f).toInt()
        return FrameLayout(requireContext()).apply {
            id = View.generateViewId()
            layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, height)
            minimumHeight = height
        }
    }

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        if (savedInstanceState == null) {
            childFragmentManager.beginTransaction().replace(view.id, SettingsFragment()).commit()
        }
    }

    override fun onStart() {
        super.onStart()
        (dialog as? BottomSheetDialog)?.behavior?.apply {
            state = BottomSheetBehavior.STATE_EXPANDED
            skipCollapsed = true
        }
        // Keep the camera bright behind the sheet so effect changes can be judged live.
        dialog?.window?.setDimAmount(0.15f)
    }
}

class SettingsFragment : PreferenceFragmentCompat(), SharedPreferences.OnSharedPreferenceChangeListener {

    private val activity get() = requireActivity() as MainActivity

    override fun onCreatePreferences(savedInstanceState: Bundle?, rootKey: String?) {
        setPreferencesFromResource(R.xml.preferences, rootKey)
        val a = activity

        findPreference<ListPreference>("time_format")?.apply {
            val now = Date()
            entries = TimeFormats.PATTERNS.mapIndexed { i, p ->
                "${i + 1}. " + SimpleDateFormat(p, Locale.getDefault()).format(now)
            }.toTypedArray()
            entryValues = TimeFormats.PATTERNS.indices.map { it.toString() }.toTypedArray()
            if (value == null) value = "0"
        }
        findPreference<ListPreference>("file_name_format")?.apply {
            val s = CameraSettings.load(a)
            val now = System.currentTimeMillis()
            entries = MediaOutput.FILE_NAME_FORMATS.map {
                MediaOutput.fileName(it, s.copy(filePrefix = ""), TelemetryState(), now, sample = true)
                    .replace(Regex("[0-9a-f]{32}"), "7de1cb5090314ca18fcedf7470306978(unique id)")
            }.toTypedArray()
            entryValues = MediaOutput.FILE_NAME_FORMATS.indices.map { it.toString() }.toTypedArray()
            if (value == null) value = "1"
        }
        findPreference<ListPreference>("photo_resolution")?.apply {
            val sizes = a.supportedPhotoSizes()
            entries = (listOf("Highest available") + sizes.map { s ->
                val (w, h) = s.split('x').map { it.toLong() }
                String.format(Locale.US, "%d x %d  (%.1f MP)", w, h, w * h / 1_000_000.0)
            }).toTypedArray()
            entryValues = (listOf("max") + sizes).toTypedArray()
            if (value == null || value !in entryValues) value = "max"
        }
        findPreference<ListPreference>("white_balance")?.let { filter(it, a.supportedWhiteBalance()) }
        findPreference<ListPreference>("color_effect")?.let { filter(it, a.supportedColorEffects()) }

        click("pick_location") { a.showLocationPicker() }
        click("pick_logo") { a.pickLogo() }
        click("custom_text_edit") { Dialogs.showCustomText(a) }
        click("tags_edit") { Dialogs.showTags(a) }
        click("text_order_edit") { Dialogs.showTextOrder(a) }
        click("main_buttons") { Dialogs.showMainButtons(a) }
        click("save_folder") { Dialogs.showFolders(a) }
        click("restore_defaults") {
            Dialogs.confirmRestore(a) {
                val container = (view?.parent as? View)?.id ?: return@confirmRestore
                parentFragmentManager.beginTransaction().replace(container, SettingsFragment()).commit()
            }
        }
        click("reset_index") {
            preferenceManager.sharedPreferences?.edit()?.putInt("photo_index", 1)?.apply()
            it.summary = "Next photo will be #0001"
        }
        findPreference<SwitchPreferenceCompat>("save_to_sd")?.summaryOff =
            if (a.hasSdCard()) "SD card detected – turn on to save photos & videos directly to it"
            else "No removable SD card detected (Android 10+ required)"
        refreshSummaries()
    }

    /** Hide options this camera does not support. */
    private fun filter(p: ListPreference, supported: Set<String>) {
        val keep = p.entryValues.indices.filter { p.entryValues[it].toString() in supported }
        if (keep.isEmpty()) return
        p.entries = keep.map { p.entries[it] }.toTypedArray()
        p.entryValues = keep.map { p.entryValues[it] }.toTypedArray()
        if (p.value !in p.entryValues.map { it.toString() }) p.value = p.entryValues[0].toString()
    }

    private fun click(key: String, action: (Preference) -> Unit) {
        findPreference<Preference>(key)?.setOnPreferenceClickListener { action(it); true }
    }

    private fun refreshSummaries() {
        val ctx = context ?: return
        val s = CameraSettings.load(ctx)
        findPreference<Preference>("pick_location")?.summary = s.customLocation.ifBlank { "Automatic (GPS address)" }
        findPreference<Preference>("custom_text_edit")?.summary = s.customText.ifBlank { "e.g. Good day at the zoo 🦁" }
        findPreference<Preference>("tags_edit")?.summary =
            if (s.tags.isEmpty()) "Add tags – stamped on the photo, in EXIF and usable in file names"
            else "Selected: " + s.selectedTags.joinToString(", ").ifBlank { "none" } + "  (${s.tags.size} tags)"
        findPreference<Preference>("text_order_edit")?.summary = s.textOrder.joinToString(" › ") { it.label }
        findPreference<Preference>("save_folder")?.summary = MediaOutput.folderLabel(ctx, s)
    }

    override fun onResume() {
        super.onResume()
        preferenceManager.sharedPreferences?.registerOnSharedPreferenceChangeListener(this)
        refreshSummaries()
    }

    override fun onPause() {
        preferenceManager.sharedPreferences?.unregisterOnSharedPreferenceChangeListener(this)
        super.onPause()
    }

    override fun onSharedPreferenceChanged(p: SharedPreferences?, key: String?) = refreshSummaries()
}
