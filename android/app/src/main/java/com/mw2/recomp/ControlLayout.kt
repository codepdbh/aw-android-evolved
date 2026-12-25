package com.mw2.recomp

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/** What a control does when it is touched. */
enum class ControlKind {
    /** A round button that holds one of the pad's bits while it is down. */
    BUTTON,

    /** A round button that holds a trigger down (0..255). */
    TRIGGER,

    /** Four-way pad: the bit depends on which quarter is touched. */
    DPAD,

    /** The left stick: a base with a knob that follows the finger. */
    STICK,

    /**
     * The look area: the half of the screen its centre is in, where
     * dragging turns the view. It has no size; moved across the middle in
     * the editor it becomes the other half, for a left-handed player.
     */
    LOOK,
}

/**
 * One thing on screen. Positions are fractions of the window so a layout
 * made on one phone still makes sense on another, and sizes are in
 * density-independent pixels so a button is the same size in millimetres on
 * every screen.
 */
data class ControlElement(
    val id: String,
    val kind: ControlKind,
    /** The pad bit (BUTTON), or which trigger (TRIGGER: 0 left, 1 right). */
    val value: Int,
    val label: String,
    var xFrac: Float,
    var yFrac: Float,
    var sizeDp: Float,
    var alpha: Float = 0.45f,
    var visible: Boolean = true,
    /** Tap to hold, tap again to let go. For aiming down sights and crouch. */
    var toggle: Boolean = false,
) {
    /**
     * Whether it has a size and an opacity to set. The look area has neither:
     * it is half the screen and is not drawn in play, so the editor shows
     * only its outline, at a fixed brightness.
     */
    val adjustable: Boolean get() = kind != ControlKind.LOOK
}

/**
 * The whole on-screen pad: what it is, where it came from, and how it is
 * kept. Saved as json in the app's own folder, so a layout survives an
 * update, and one bad file never stops the game starting -- it falls back to
 * the defaults instead.
 */
class ControlLayout private constructor(val elements: MutableList<ControlElement>) {

    fun find(id: String): ControlElement? = elements.firstOrNull { it.id == id }

    fun resetAll() {
        val fresh = defaults()
        elements.clear()
        elements.addAll(fresh.elements)
    }

    /** Every size as it stands, to scale the whole pad from (scaleAll). */
    fun sizes(): Map<String, Float> = elements.filter { it.adjustable }.associate { it.id to it.sizeDp }

    /** The whole pad [factor] times the sizes in [from]. */
    fun scaleAll(from: Map<String, Float>, factor: Float) {
        for (element in elements) {
            val size = from[element.id] ?: continue
            element.sizeDp = (size * factor).coerceIn(MIN_SIZE_DP, MAX_SIZE_DP)
        }
    }

    fun reset(id: String) {
        val fresh = defaults().find(id) ?: return
        val index = elements.indexOfFirst { it.id == id }
        if (index >= 0) elements[index] = fresh
    }

    fun toJson(): String {
        val array = JSONArray()
        for (element in elements) {
            val item = JSONObject()
            item.put("id", element.id)
            item.put("x", element.xFrac.toDouble())
            item.put("y", element.yFrac.toDouble())
            item.put("size", element.sizeDp.toDouble())
            item.put("alpha", element.alpha.toDouble())
            item.put("visible", element.visible)
            item.put("toggle", element.toggle)
            array.put(item)
        }
        val root = JSONObject()
        root.put("version", FORMAT_VERSION)
        root.put("elements", array)
        return root.toString(2)
    }

    fun save(context: Context) {
        try {
            val file = File(context.filesDir, FILE_NAME)
            // Written beside and moved into place: a layout being saved as
            // the process is killed must not leave a half-written file that
            // the next start cannot read.
            val temporary = File(context.filesDir, "$FILE_NAME.part")
            temporary.writeText(toJson())
            if (!temporary.renameTo(file)) {
                file.writeText(toJson())
                temporary.delete()
            }
        } catch (_: Throwable) {
            // A layout that cannot be saved is a small loss; crashing over
            // it would be a large one.
        }
    }

    companion object {
        private const val FILE_NAME = "controls.json"
        private const val FORMAT_VERSION = 4

        /** The sizes the editor lets a button, a stick or the D-pad have. */
        const val MIN_SIZE_DP = 36f
        const val MAX_SIZE_DP = 200f

        fun load(context: Context): ControlLayout {
            val layout = defaults()
            val file = File(context.filesDir, FILE_NAME)
            if (!file.exists()) return layout
            try {
                val root = JSONObject(file.readText())
                val version = root.optInt("version", 1)
                if (version < 2) {
                    // Automatically upgrade to authentic dual joystick layout
                    try { file.delete() } catch (_: Throwable) {}
                    return layout
                }
                val array = root.optJSONArray("elements") ?: return layout
                for (i in 0 until array.length()) {
                    val item = array.optJSONObject(i) ?: continue
                    // Only what the app still knows about: an element dropped
                    // in a later version is ignored rather than resurrected,
                    // and a new one keeps its default.
                    val element = layout.find(item.optString("id")) ?: continue
                    element.xFrac = item.optDouble("x", element.xFrac.toDouble())
                        .toFloat().coerceIn(0.02f, 0.98f)
                    element.yFrac = item.optDouble("y", element.yFrac.toDouble())
                        .toFloat().coerceIn(0.02f, 0.98f)
                    element.sizeDp = item.optDouble("size", element.sizeDp.toDouble())
                        .toFloat().coerceIn(32f, 900f)
                    element.alpha = item.optDouble("alpha", element.alpha.toDouble())
                        .toFloat().coerceIn(0.05f, 1f)
                    element.visible = item.optBoolean("visible", element.visible)
                    element.toggle = item.optBoolean("toggle", element.toggle)
                }
                // A layout from before the look area turned the view by an
                // angle keeps where the player put everything, but not the
                // right stick it was saved with: that stick was there
                // because every layout began with it, in the middle of the
                // look area. It can be shown again in the editor.
                if (version < 3) layout.find("right_stick")?.visible = false
            } catch (_: Throwable) {
                return defaults()
            }
            return layout
        }

        /**
         * Where everything starts. Thumbs reach the bottom corners, so
         * movement and Fire live there, with every action a shooter needs in a
         * firefight in a ring around Fire.
         */
        fun defaults(): ControlLayout = ControlLayout(
            mutableListOf(
                // The whole right half is the look area, under the buttons:
                // it is hit-tested last, so a finger that lands on a button
                // presses the button and a finger anywhere else turns the view.
                ControlElement("look", ControlKind.LOOK, 0, "Look", 0.75f, 0.5f, 560f, 0.0f),

                // Left thumb: movement, with sprint beside it.
                ControlElement("stick", ControlKind.STICK, 0, "LS", 0.15f, 0.70f, 150f),
                ControlElement("l3", ControlKind.BUTTON, NativeBridge.L3, "Run", 0.315f, 0.62f, 46f),
                // Right thumb: a stick to look with. It turns the view at the
                // game's own speed while it is held over; a drag anywhere
                // else on the right half turns it by the finger's movement.
                ControlElement("right_stick", ControlKind.STICK, 1, "RS", 0.78f, 0.73f, 112f),

                // Left index finger: a second Fire, to shoot while the right
                // thumb turns the view, the tactical and the D-pad.
                ControlElement("dpad", ControlKind.DPAD, 0, "D-pad", 0.10f, 0.24f, 100f),
                ControlElement("fire_left", ControlKind.TRIGGER, 1, "Fire", 0.25f, 0.36f, 56f),
                ControlElement("lb", ControlKind.BUTTON, NativeBridge.LB, "LB", 0.25f, 0.14f, 46f),

                // Around that stick, each a short slide away and clear of one
                // another on a phone 640 by 360 dp (ControlLayoutTest).
                ControlElement("rt", ControlKind.TRIGGER, 1, "Fire", 0.935f, 0.42f, 72f),
                ControlElement("lt", ControlKind.TRIGGER, 0, "Aim", 0.735f, 0.46f, 58f, toggle = true),
                ControlElement("a", ControlKind.BUTTON, NativeBridge.A, "A", 0.945f, 0.62f, 50f),
                ControlElement("b", ControlKind.BUTTON, NativeBridge.B, "B", 0.945f, 0.77f, 46f),
                ControlElement("x", ControlKind.BUTTON, NativeBridge.X, "X", 0.83f, 0.46f, 48f),
                ControlElement("y", ControlKind.BUTTON, NativeBridge.Y, "Y", 0.83f, 0.31f, 46f),
                ControlElement("r3", ControlKind.BUTTON, NativeBridge.R3, "Melee", 0.94f, 0.915f, 42f),
                ControlElement("rb", ControlKind.BUTTON, NativeBridge.RB, "RB", 0.655f, 0.58f, 44f),

                ControlElement("start", ControlKind.BUTTON, NativeBridge.START, "Start", 0.58f, 0.075f, 42f, 0.35f),
                ControlElement("back", ControlKind.BUTTON, NativeBridge.BACK, "Back", 0.42f, 0.075f, 42f, 0.35f),

                // Push-to-talk, between Back and Start. Hidden unless voice
                // chat is on: GameActivity decides that at every start.
                ControlElement("talk", ControlKind.BUTTON, NativeBridge.TALK, "Talk", 0.50f, 0.075f, 42f, 0.35f, visible = false),
            )
        )
    }
}
