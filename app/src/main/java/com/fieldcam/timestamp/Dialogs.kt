package com.fieldcam.timestamp

import android.annotation.SuppressLint
import android.graphics.Color
import android.text.InputType
import android.view.Gravity
import android.view.ViewGroup
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AlertDialog
import androidx.core.content.edit
import androidx.recyclerview.widget.ItemTouchHelper
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import com.google.android.material.chip.Chip
import com.google.android.material.chip.ChipGroup

/** The extra dialogs: tags, custom text presets, text order, main-screen buttons, folders, restore. */
object Dialogs {

    private fun MainActivity.dp(v: Int) = (v * resources.displayMetrics.density).toInt()
    private fun MainActivity.prefs() = CameraSettings.prefs(this)

    // ------------------------------------------------------------------ tags

    fun showTags(a: MainActivity) {
        val group = ChipGroup(a).apply { setPadding(a.dp(16), a.dp(12), a.dp(16), a.dp(8)) }
        val tip = TextView(a).apply {
            text = "Tips: selected tags are stamped on the photo and added to the EXIF metadata. " +
                "Touch a tag to select or unselect, long press to delete.\n" +
                "You can import tags from a .txt file: one per line or separated by #"
            setPadding(a.dp(16), a.dp(8), a.dp(16), a.dp(8))
            textSize = 13f
        }
        val box = LinearLayout(a).apply {
            orientation = LinearLayout.VERTICAL
            addView(ScrollView(a).apply {
                addView(group)
                layoutParams = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f)
                minimumHeight = a.dp(260)
            })
            addView(tip)
        }

        fun refresh() {
            group.removeAllViews()
            val s = CameraSettings.load(a)
            group.addView(Chip(a).apply {
                text = "＋ Add Tag"
                chipStrokeWidth = a.dp(1).toFloat()
                setOnClickListener { promptText(a, "Add tag", "", "e.g. Site A") { t ->
                    val tag = t.trim().removePrefix("#")
                    if (tag.isNotEmpty()) {
                        val cur = CameraSettings.load(a)
                        if (tag !in cur.tags) a.prefs().edit {
                            putString("tags", CameraSettings.toJson(cur.tags + tag))
                            putString("selected_tags", CameraSettings.toJson(cur.selectedTags + tag))
                        }
                        refresh()
                    }
                } }
            })
            for (tag in s.tags) group.addView(Chip(a).apply {
                text = tag
                isCheckable = true
                isChecked = tag in s.selectedTags
                setOnCheckedChangeListener { _, checked ->
                    val cur = CameraSettings.load(a)
                    val sel = if (checked) (cur.selectedTags + tag).distinct() else cur.selectedTags - tag
                    a.prefs().edit { putString("selected_tags", CameraSettings.toJson(sel)) }
                }
                setOnLongClickListener {
                    AlertDialog.Builder(a).setMessage("Delete tag \"$tag\"?")
                        .setPositiveButton("Delete") { _, _ ->
                            val cur = CameraSettings.load(a)
                            a.prefs().edit {
                                putString("tags", CameraSettings.toJson(cur.tags - tag))
                                putString("selected_tags", CameraSettings.toJson(cur.selectedTags - tag))
                            }
                            refresh()
                        }.setNegativeButton("Cancel", null).show()
                    true
                }
            })
        }
        refresh()
        a.onTagsImported = { refresh() }

        val dialog = AlertDialog.Builder(a)
            .setTitle("Tags")
            .setView(box)
            .setPositiveButton("OK", null)
            .setNeutralButton("Import", null)
            .setNegativeButton("Delete all", null)
            .show()
        dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener { a.importTags() }
        dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener {
            AlertDialog.Builder(a).setMessage("Delete all tags?")
                .setPositiveButton("Delete all") { _, _ ->
                    a.prefs().edit { putString("tags", "[]"); putString("selected_tags", "[]") }
                    refresh()
                }.setNegativeButton("Cancel", null).show()
        }
        dialog.setOnDismissListener { a.onTagsImported = null }
    }

    fun addImportedTags(a: MainActivity, text: String) {
        val new = text.split('\n', '#', '\r').map { it.trim() }.filter { it.isNotEmpty() }
        val cur = CameraSettings.load(a)
        val merged = (cur.tags + new).distinct()
        a.prefs().edit { putString("tags", CameraSettings.toJson(merged)) }
        Toast.makeText(a, "Imported ${merged.size - cur.tags.size} tags", Toast.LENGTH_SHORT).show()
    }

    // ----------------------------------------------------------- custom text

    fun showCustomText(a: MainActivity) {
        val s = CameraSettings.load(a)
        val input = EditText(a).apply {
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
            minLines = 2
            gravity = Gravity.TOP
            hint = "Display custom text on camera\nSupports multi-line and emoji 😀"
            setText(s.customText)
        }
        val wrap = LinearLayout(a).apply { setPadding(a.dp(20), a.dp(8), a.dp(20), 0); addView(input,
            LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)) }
        val dialog = AlertDialog.Builder(a)
            .setTitle("Custom text")
            .setView(wrap)
            .setPositiveButton("OK") { _, _ -> a.prefs().edit { putString("custom_text", input.text.toString()) } }
            .setNeutralButton("Load", null)
            .setNegativeButton("Save", null)
            .show()
        dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener {
            val t = input.text.toString().trim()
            if (t.isEmpty()) return@setOnClickListener
            val presets = CameraSettings.jsonList(a.prefs().getString("custom_text_presets", null))
            a.prefs().edit { putString("custom_text_presets", CameraSettings.toJson((listOf(t) + presets).distinct())) }
            Toast.makeText(a, "Saved – use Load to reuse it", Toast.LENGTH_SHORT).show()
        }
        dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener {
            val presets = CameraSettings.jsonList(a.prefs().getString("custom_text_presets", null))
            if (presets.isEmpty()) { Toast.makeText(a, "No saved texts yet – tap Save first", Toast.LENGTH_SHORT).show(); return@setOnClickListener }
            val list = AlertDialog.Builder(a)
                .setTitle("Load saved text (long press to delete)")
                .setItems(presets.toTypedArray()) { _, i -> input.setText(presets[i]); input.setSelection(input.text.length) }
                .setNegativeButton("Cancel", null)
                .show()
            list.listView.setOnItemLongClickListener { _, _, i, _ ->
                a.prefs().edit { putString("custom_text_presets", CameraSettings.toJson(presets - presets[i])) }
                list.dismiss()
                Toast.makeText(a, "Deleted", Toast.LENGTH_SHORT).show()
                true
            }
        }
    }

    // ------------------------------------------------------------ text order

    @SuppressLint("ClickableViewAccessibility", "NotifyDataSetChanged")
    fun showTextOrder(a: MainActivity) {
        val items = CameraSettings.load(a).textOrder.toMutableList()
        val adapter = object : RecyclerView.Adapter<RecyclerView.ViewHolder>() {
            override fun onCreateViewHolder(parent: ViewGroup, viewType: Int) =
                object : RecyclerView.ViewHolder(TextView(a).apply {
                    layoutParams = RecyclerView.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, a.dp(56))
                    gravity = Gravity.CENTER_VERTICAL
                    setPadding(a.dp(24), 0, a.dp(24), 0)
                    textSize = 18f
                }) {}
            override fun getItemCount() = items.size
            override fun onBindViewHolder(holder: RecyclerView.ViewHolder, position: Int) {
                (holder.itemView as TextView).text = "☰   " + items[position].label
            }
        }
        val rv = RecyclerView(a).apply {
            layoutManager = LinearLayoutManager(a)
            this.adapter = adapter
        }
        ItemTouchHelper(object : ItemTouchHelper.SimpleCallback(ItemTouchHelper.UP or ItemTouchHelper.DOWN, 0) {
            override fun onMove(rv: RecyclerView, vh: RecyclerView.ViewHolder, target: RecyclerView.ViewHolder): Boolean {
                val from = vh.bindingAdapterPosition; val to = target.bindingAdapterPosition
                items.add(to, items.removeAt(from)); adapter.notifyItemMoved(from, to); return true
            }
            override fun onSwiped(vh: RecyclerView.ViewHolder, direction: Int) = Unit
            override fun onSelectedChanged(vh: RecyclerView.ViewHolder?, state: Int) {
                super.onSelectedChanged(vh, state)
                vh?.itemView?.setBackgroundColor(Color.argb(40, 0, 172, 220))
            }
            override fun clearView(rv: RecyclerView, vh: RecyclerView.ViewHolder) {
                super.clearView(rv, vh); vh.itemView.setBackgroundColor(Color.TRANSPARENT)
            }
        }).attachToRecyclerView(rv)
        val box = LinearLayout(a).apply {
            orientation = LinearLayout.VERTICAL
            addView(TextView(a).apply {
                text = "Tips: long press and drag to change the text order"
                setPadding(a.dp(24), a.dp(8), a.dp(24), a.dp(8))
            })
            addView(rv)
        }
        val dialog = AlertDialog.Builder(a)
            .setTitle("Change text order")
            .setView(box)
            .setPositiveButton("OK") { _, _ -> a.prefs().edit { putString("text_order", items.joinToString(",") { it.name }) } }
            .setNegativeButton("Cancel", null)
            .setNeutralButton("Restore", null)
            .show()
        dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener {
            items.clear(); items.addAll(TextLine.DEFAULT_ORDER); adapter.notifyDataSetChanged()
        }
    }

    // ----------------------------------------------------- main-screen buttons

    fun showMainButtons(a: MainActivity) {
        val keys = arrayOf("btn_timer", "btn_custom_text", "btn_tag", "btn_lock")
        val labels = arrayOf("Timer", "Custom text", "Tag", "Lock screen")
        val p = a.prefs()
        val checked = BooleanArray(keys.size) { p.getBoolean(keys[it], false) }
        AlertDialog.Builder(a)
            .setTitle("Display button on the main interface")
            .setMultiChoiceItems(labels, checked) { _, i, on -> p.edit { putBoolean(keys[i], on) } }
            .setPositiveButton("Close", null)
            .show()
    }

    // ---------------------------------------------------------------- folder

    fun showFolders(a: MainActivity) {
        val s = CameraSettings.load(a)
        val options = MediaOutput.PRESET_FOLDERS + "📁 Select any folder (Documents, SD card…)"
        val current = if (s.saveFolderUri.isNotBlank()) options.lastIndex else MediaOutput.PRESET_FOLDERS.indexOf(s.saveFolderName)
        AlertDialog.Builder(a)
            .setTitle("Save folder\nNow: " + MediaOutput.folderLabel(a, s))
            .setSingleChoiceItems(options.toTypedArray(), current) { d, i ->
                d.dismiss()
                if (i == options.lastIndex) a.pickFolder()
                else a.prefs().edit { putString("save_folder_name", options[i]); putString("save_folder_uri", "") }
            }
            .setNegativeButton("Cancel", null)
            .show()
    }

    // --------------------------------------------------------------- restore

    fun confirmRestore(a: MainActivity, done: () -> Unit) {
        AlertDialog.Builder(a)
            .setTitle("Restore default settings?")
            .setMessage("All watermark and camera settings go back to their defaults. Your tags, saved texts and logo are kept.")
            .setPositiveButton("Restore") { _, _ ->
                val p = a.prefs()
                val keep = listOf("tags", "custom_text_presets", "photo_index")
                val saved = keep.associateWith { p.all[it] }
                p.edit(commit = true) {
                    clear()
                    saved.forEach { (k, v) -> when (v) { is String -> putString(k, v); is Int -> putInt(k, v) } }
                }
                a.reloadAllSettings()
                done()
            }
            .setNegativeButton("Cancel", null)
            .show()
    }

    // ---------------------------------------------------------------- helper

    fun promptText(a: MainActivity, title: String, value: String, hint: String, onOk: (String) -> Unit) {
        val input = EditText(a).apply { setText(value); this.hint = hint; setSingleLine() }
        val wrap = LinearLayout(a).apply { setPadding(a.dp(20), a.dp(8), a.dp(20), 0); addView(input,
            LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)) }
        AlertDialog.Builder(a).setTitle(title).setView(wrap)
            .setPositiveButton("OK") { _, _ -> onOk(input.text.toString()) }
            .setNegativeButton("Cancel", null).show()
    }
}
