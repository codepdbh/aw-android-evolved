package com.mw2.recomp

import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Typeface
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.sin

/**
 * The on-screen pad in the style of the Android Evolved ports (NFSU2's and
 * MC3's): dark round buttons with a white ring, a drawn icon that says what
 * the button does in this game, and orange while it is held. The four face
 * buttons keep their letter, small, in the pad's colour: the game's menus
 * and prompts name them by it.
 */
class ControlIcons(private val density: Float) {

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeCap = Paint.Cap.ROUND
        strokeJoin = Paint.Join.ROUND
    }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = Typeface.DEFAULT_BOLD
    }
    private val path = Path()

    /** The opacity the player gave the control, against the one it starts with. */
    private var strength = 1f

    private fun tint(color: Int): Int =
        Color.argb((Color.alpha(color) * strength).toInt().coerceIn(0, 255), Color.red(color), Color.green(color), Color.blue(color))

    private fun strengthOf(alpha: Float, faded: Boolean) = (alpha / DEFAULT_ALPHA).coerceIn(0.1f, 1.6f) * (if (faded) 0.4f else 1f)

    fun button(canvas: Canvas, element: ControlElement, cx: Float, cy: Float, r: Float, on: Boolean, latched: Boolean, alpha: Float, faded: Boolean) {
        strength = strengthOf(alpha, faded)
        val face = faceColor(element.id)
        fill.color = tint(0x55000000)
        canvas.drawCircle(cx, cy + r * 0.06f, r, fill)
        fill.color = tint(if (on) PRESSED else BODY)
        canvas.drawCircle(cx, cy, r, fill)
        line.strokeWidth = max(1.6f, r * 0.06f)
        line.color = tint(if (on) PRESSED_RING else if (face != 0) face else RING)
        canvas.drawCircle(cx, cy, r - line.strokeWidth / 2f, line)

        val ink = tint(if (on) PRESSED_INK else INK)
        line.color = ink
        fill.color = ink
        line.strokeWidth = max(2.2f, r * 0.085f)
        icon(canvas, element, cx, if (face != 0) cy - r * 0.1f else cy, r * 0.44f)
        if (face != 0) {
            text.textSize = r * 0.42f
            text.color = tint(if (on) PRESSED_INK else face)
            canvas.drawText(element.label, cx, cy + r * 0.8f, text)
        }
        // Tapped to hold (Aim starts that way): a dot says it is still down.
        if (latched) {
            fill.color = tint(PRESSED_RING)
            canvas.drawCircle(cx, cy - r * 0.76f, 3f * density, fill)
        }
    }

    fun stick(canvas: Canvas, cx: Float, cy: Float, r: Float, x: Float, y: Float, moved: Boolean, alpha: Float, faded: Boolean) {
        strength = strengthOf(alpha, faded)
        fill.color = tint(0x66141C26)
        canvas.drawCircle(cx, cy, r, fill)
        line.strokeWidth = max(1.6f, r * 0.03f)
        line.color = tint(if (moved) PRESSED_RING else 0x73FFFFFF)
        canvas.drawCircle(cx, cy, r - line.strokeWidth / 2f, line)
        line.color = tint(0x59FFFFFF)
        line.strokeWidth = max(2f, r * 0.035f)
        val out = r * 0.82f
        val size = r * 0.09f
        chevron(canvas, cx, cy - out, size, 0f, -1f)
        chevron(canvas, cx, cy + out, size, 0f, 1f)
        chevron(canvas, cx - out, cy, size, -1f, 0f)
        chevron(canvas, cx + out, cy, size, 1f, 0f)
        val knob = r * 0.4f
        val kx = cx + x * (r - knob)
        val ky = cy - y * (r - knob)
        fill.color = tint(if (moved) PRESSED else 0xCC3A4654.toInt())
        canvas.drawCircle(kx, ky, knob, fill)
        line.color = tint(0xB3FFFFFF.toInt())
        canvas.drawCircle(kx, ky, knob - line.strokeWidth / 2f, line)
    }

    fun dpad(canvas: Canvas, cx: Float, cy: Float, r: Float, bits: Int, alpha: Float, faded: Boolean) {
        strength = strengthOf(alpha, faded)
        fill.color = tint(BODY)
        canvas.drawCircle(cx, cy, r, fill)
        line.strokeWidth = max(1.6f, r * 0.04f)
        line.color = tint(RING)
        canvas.drawCircle(cx, cy, r - line.strokeWidth / 2f, line)
        arm(canvas, cx, cy, r, 0f, -1f, bits and NativeBridge.UP != 0)
        arm(canvas, cx, cy, r, 0f, 1f, bits and NativeBridge.DOWN != 0)
        arm(canvas, cx, cy, r, -1f, 0f, bits and NativeBridge.LEFT != 0)
        arm(canvas, cx, cy, r, 1f, 0f, bits and NativeBridge.RIGHT != 0)
    }

    private fun arm(canvas: Canvas, cx: Float, cy: Float, r: Float, dx: Float, dy: Float, on: Boolean) {
        val x = cx + dx * r * 0.62f
        val y = cy + dy * r * 0.62f
        if (on) {
            fill.color = tint(PRESSED)
            canvas.drawCircle(x, y, r * 0.3f, fill)
        }
        line.color = tint(if (on) PRESSED_INK else INK)
        line.strokeWidth = max(2.2f, r * 0.07f)
        chevron(canvas, x, y, r * 0.16f, dx, dy)
    }

    /** An open arrow head that points to ([dx], [dy]). */
    private fun chevron(canvas: Canvas, x: Float, y: Float, s: Float, dx: Float, dy: Float) {
        path.reset()
        path.moveTo(x - dx * s * 0.5f - dy * s, y - dy * s * 0.5f - dx * s)
        path.lineTo(x + dx * s * 0.5f, y + dy * s * 0.5f)
        path.lineTo(x - dx * s * 0.5f + dy * s, y - dy * s * 0.5f + dx * s)
        canvas.drawPath(path, line)
    }

    /** Points in units of [s] around the centre, joined up. */
    private fun shape(canvas: Canvas, cx: Float, cy: Float, s: Float, paint: Paint, close: Boolean, vararg points: Float) {
        path.reset()
        path.moveTo(cx + points[0] * s, cy + points[1] * s)
        for (i in 2 until points.size step 2) path.lineTo(cx + points[i] * s, cy + points[i + 1] * s)
        if (close) path.close()
        canvas.drawPath(path, paint)
    }

    private fun icon(canvas: Canvas, element: ControlElement, cx: Float, cy: Float, s: Float) {
        when (element.id) {
            // Three rounds side by side.
            "rt", "fire_left" -> for (i in -1..1) {
                val x = cx + i * s * 0.66f
                val half = s * 0.2f
                path.reset()
                path.moveTo(x - half, cy + s * 0.5f)
                path.lineTo(x - half, cy - s * 0.2f)
                path.quadTo(x - half, cy - s * 0.65f, x, cy - s * 0.95f)
                path.quadTo(x + half, cy - s * 0.65f, x + half, cy - s * 0.2f)
                path.lineTo(x + half, cy + s * 0.5f)
                path.close()
                canvas.drawPath(path, fill)
                canvas.drawRect(x - half, cy + s * 0.64f, x + half, cy + s * 0.88f, fill)
            }
            // A sight: ring, cross and point.
            "lt" -> {
                canvas.drawCircle(cx, cy, s * 0.7f, line)
                canvas.drawLine(cx, cy - s * 1.05f, cx, cy - s * 0.42f, line)
                canvas.drawLine(cx, cy + s * 0.42f, cx, cy + s * 1.05f, line)
                canvas.drawLine(cx - s * 1.05f, cy, cx - s * 0.42f, cy, line)
                canvas.drawLine(cx + s * 0.42f, cy, cx + s * 1.05f, cy, line)
                canvas.drawCircle(cx, cy, s * 0.13f, fill)
            }
            // Boost jump: two arrow heads up.
            "a" -> {
                chevron(canvas, cx, cy - s * 0.35f, s * 0.62f, 0f, -1f)
                chevron(canvas, cx, cy + s * 0.3f, s * 0.62f, 0f, -1f)
            }
            // Crouch: a head and a knee.
            "b" -> {
                canvas.drawCircle(cx + s * 0.18f, cy - s * 0.66f, s * 0.22f, fill)
                shape(canvas, cx, cy, s, line, false, 0.0f, -0.28f, -0.42f, 0.22f, 0.32f, 0.22f, 0.1f, 0.74f, 0.48f, 0.74f)
                shape(canvas, cx, cy, s, line, false, -0.42f, 0.22f, -0.6f, 0.74f)
            }
            // Reload: a magazine with an arrow around it.
            "x" -> {
                canvas.drawArc(cx - s * 0.86f, cy - s * 0.86f, cx + s * 0.86f, cy + s * 0.86f, -50f, 280f, false, line)
                val end = Math.toRadians(-50.0)
                val ex = cx + cos(end).toFloat() * s * 0.86f
                val ey = cy + sin(end).toFloat() * s * 0.86f
                shape(canvas, ex, ey, s, line, false, -0.42f, -0.12f, 0f, 0f, 0.08f, -0.42f)
                canvas.drawRoundRect(cx - s * 0.2f, cy - s * 0.4f, cx + s * 0.2f, cy + s * 0.4f, s * 0.08f, s * 0.08f, fill)
            }
            // Change weapon: an arrow each way.
            "y" -> {
                shape(canvas, cx, cy, s, line, false, -0.8f, -0.32f, 0.8f, -0.32f, 0.45f, -0.68f)
                shape(canvas, cx, cy, s, line, false, 0.8f, 0.36f, -0.8f, 0.36f, -0.45f, 0.72f)
            }
            // Grenade.
            "rb" -> {
                canvas.drawCircle(cx - s * 0.08f, cy + s * 0.25f, s * 0.6f, fill)
                canvas.drawRect(cx - s * 0.3f, cy - s * 0.62f, cx + s * 0.14f, cy - s * 0.2f, fill)
                shape(canvas, cx, cy, s, line, false, -0.1f, -0.74f, 0.42f, -0.74f, 0.74f, -0.1f)
            }
            // Tactical: a flash.
            "lb" -> shape(canvas, cx, cy, s, fill, true, 0.22f, -1f, -0.62f, 0.16f, -0.06f, 0.16f, -0.22f, 1f, 0.62f, -0.2f, 0.06f, -0.2f)
            // Sprint: a runner's two strides, as arrow heads to the side.
            "l3" -> {
                canvas.drawCircle(cx + s * 0.34f, cy - s * 0.78f, s * 0.2f, fill)
                shape(canvas, cx, cy, s, line, false, -0.5f, -0.2f, -0.12f, -0.46f, 0.26f, -0.34f, 0.02f, 0.16f, 0.36f, 0.42f, 0.22f, 0.92f)
                shape(canvas, cx, cy, s, line, false, 0.02f, 0.16f, -0.24f, 0.56f, -0.74f, 0.56f)
                shape(canvas, cx, cy, s, line, false, 0.26f, -0.34f, 0.46f, -0.02f, 0.78f, -0.08f)
            }
            // Melee: a knife.
            "r3" -> {
                shape(canvas, cx, cy, s, fill, true, 0.88f, -0.88f, 0.72f, -0.3f, 0.02f, 0.4f, -0.26f, 0.12f)
                canvas.drawLine(cx - s * 0.46f, cy - s * 0.02f, cx + s * 0.16f, cy + s * 0.6f, line)
                canvas.drawLine(cx - s * 0.26f, cy + s * 0.3f, cx - s * 0.76f, cy + s * 0.8f, line)
            }
            "start" -> {
                canvas.drawRoundRect(cx - s * 0.6f, cy - s * 0.7f, cx - s * 0.18f, cy + s * 0.7f, s * 0.12f, s * 0.12f, fill)
                canvas.drawRoundRect(cx + s * 0.18f, cy - s * 0.7f, cx + s * 0.6f, cy + s * 0.7f, s * 0.12f, s * 0.12f, fill)
            }
            // Objectives and the scoreboard: a list.
            "back" -> for (i in -1..1) {
                canvas.drawCircle(cx - s * 0.7f, cy + i * s * 0.6f, s * 0.12f, fill)
                canvas.drawLine(cx - s * 0.3f, cy + i * s * 0.6f, cx + s * 0.8f, cy + i * s * 0.6f, line)
            }
            "talk" -> {
                canvas.drawRoundRect(cx - s * 0.3f, cy - s * 0.9f, cx + s * 0.3f, cy + s * 0.2f, s * 0.3f, s * 0.3f, fill)
                canvas.drawArc(cx - s * 0.6f, cy - s * 0.6f, cx + s * 0.6f, cy + s * 0.55f, 0f, 180f, false, line)
                canvas.drawLine(cx, cy + s * 0.55f, cx, cy + s * 0.92f, line)
            }
            else -> {
                text.textSize = s * (if (element.label.length > 2) 1f else 1.6f)
                text.color = fill.color
                canvas.drawText(element.label, cx, cy - (text.ascent() + text.descent()) / 2f, text)
            }
        }
    }

    private fun faceColor(id: String): Int = when (id) {
        "a" -> 0xFF74DF8E.toInt()
        "b" -> 0xFFFF7F86.toInt()
        "x" -> 0xFF80B8FF.toInt()
        "y" -> 0xFFFFD778.toInt()
        else -> 0
    }

    private companion object {
        const val DEFAULT_ALPHA = 0.45f
        const val BODY = 0x8C141C26.toInt()
        const val RING = 0x8CFFFFFF.toInt()
        const val INK = 0xE6FFFFFF.toInt()
        const val PRESSED = 0xD0FF9A32.toInt()
        const val PRESSED_RING = 0xFFFFD18A.toInt()
        const val PRESSED_INK = 0xFFFFF4E2.toInt()
    }
}
