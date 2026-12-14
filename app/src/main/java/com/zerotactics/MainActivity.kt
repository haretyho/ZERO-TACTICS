package com.zerotactics

import android.app.Activity
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import kotlin.math.min
import kotlin.math.sqrt

class MainActivity : Activity() {
    private lateinit var gameView: GLSurfaceView
    private lateinit var renderer: ZeroRenderer
    private lateinit var input: InputView
    private lateinit var menu: LinearLayout
    private lateinit var hud: TextView
    private lateinit var pauseButton: Button
    private lateinit var mapLabel: TextView
    private val handler = Handler(Looper.getMainLooper())
    private var running = false
    private var selectedMap = 0
    private val mapNames = arrayOf("TRAINING YARD", "DUST OUTPOST", "NIGHT DEPOT", "INDUSTRIAL")
    private val weaponNames = arrayOf("ASSAULT", "PISTOL", "SHOTGUN")

    private val stats = object : Runnable {
        override fun run() {
            if (!running) return
            val hp = renderer.health()
            val kills = renderer.kills()
            val ammo = renderer.ammo()
            val reserve = renderer.reserve()
            val weapon = renderer.weapon().coerceIn(0, 2)
            hud.text = when { hp <= 0 -> "ПОРАЖЕНИЕ   •   ЦЕЛИ $kills/6"; kills >= 6 -> "ПОБЕДА   •   ВСЕ ЦЕЛИ ВЫПОЛНЕНЫ"; else -> "HP $hp     ${weaponNames[weapon]}   $ammo / $reserve     ЦЕЛИ $kills/6" }
            handler.postDelayed(this, 160)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        hideSystemUi()
        renderer = ZeroRenderer()
        gameView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(2)
            setRenderer(renderer)
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
            preserveEGLContextOnPause = false
        }
        val root = FrameLayout(this)
        root.addView(gameView, FrameLayout.LayoutParams(-1, -1))
        input = InputView().apply { visibility = View.GONE }
        root.addView(input, FrameLayout.LayoutParams(-1, -1))

        hud = TextView(this).apply {
            text = "HP 100     ASSAULT 30 / 120     ЦЕЛИ 0/6"
            setTextColor(Color.WHITE)
            textSize = 14f
            typeface = Typeface.create("sans-serif-condensed", Typeface.BOLD)
            setShadowLayer(5f, 1f, 1f, Color.BLACK)
            gravity = Gravity.CENTER
            setBackgroundColor(Color.argb(65, 0, 0, 0))
            visibility = View.GONE
        }
        val hpParams = FrameLayout.LayoutParams(-2, dp(42), Gravity.TOP or Gravity.CENTER_HORIZONTAL)
        hpParams.topMargin = dp(7)
        root.addView(hud, hpParams)

        pauseButton = Button(this).apply {
            text = "Ⅱ"
            textSize = 18f
            setOnClickListener { showMenu() }
        }
        val pauseParams = FrameLayout.LayoutParams(dp(54), dp(48), Gravity.TOP or Gravity.END)
        pauseParams.setMargins(0, dp(7), dp(10), 0)
        root.addView(pauseButton, pauseParams)
        pauseButton.visibility = View.GONE

        val reloadButton = overlayButton("RELOAD") { renderer.reload() }
        val reloadParams = FrameLayout.LayoutParams(dp(92), dp(46), Gravity.END or Gravity.CENTER_VERTICAL)
        reloadParams.setMargins(0, 0, dp(14), dp(90))
        root.addView(reloadButton, reloadParams)
        reloadButton.visibility = View.GONE
        val weaponButton = overlayButton("WEAPON") { renderer.nextWeapon() }
        val weaponParams = FrameLayout.LayoutParams(dp(92), dp(46), Gravity.END or Gravity.CENTER_VERTICAL)
        weaponParams.setMargins(0, dp(90), dp(14), 0)
        root.addView(weaponButton, weaponParams)
        weaponButton.visibility = View.GONE

        menu = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(24), dp(18), dp(24), dp(18))
            setBackgroundColor(Color.argb(245, 5, 11, 20))
        }
        val title = TextView(this).apply {
            text = "ZERO — TACTICS"
            setTextColor(Color.WHITE)
            textSize = 34f
            letterSpacing = .16f
            typeface = Typeface.create("sans-serif", Typeface.BOLD)
            gravity = Gravity.CENTER
        }
        menu.addView(title, LinearLayout.LayoutParams(-1, -2))
        val subtitle = TextView(this).apply {
            text = "TACTICAL FPS  •  ANDROID BUILD"
            setTextColor(Color.rgb(85, 190, 225))
            textSize = 11f
            gravity = Gravity.CENTER
            setPadding(0, dp(8), 0, dp(14))
        }
        menu.addView(subtitle, LinearLayout.LayoutParams(-1, -2))
        mapLabel = TextView(this).apply {
            text = "КАРТА: ${mapNames[selectedMap]}"
            setTextColor(Color.WHITE)
            textSize = 14f
            gravity = Gravity.CENTER
            setPadding(0, dp(4), 0, dp(8))
        }
        menu.addView(mapLabel, LinearLayout.LayoutParams(-1, -2))
        addMenuButton("ВЫБРАТЬ КАРТУ") {
            selectedMap = (selectedMap + 1) % mapNames.size
            mapLabel.text = "КАРТА: ${mapNames[selectedMap]}"
            gameView.queueEvent { renderer.setMap(selectedMap) }
        }
        addMenuButton("НАЧАТЬ МАТЧ") { startGame() }
        addMenuButton("УПРАВЛЕНИЕ") {
            subtitle.text = "ЛЕВЫЙ СТИК — ДВИЖЕНИЕ  •  ПРАВАЯ ЧАСТЬ — ОБЗОР\nFIRE — ОГОНЬ  •  RELOAD — ПЕРЕЗАРЯДКА\nWEAPON — СМЕНА ОРУЖИЯ  •  JUMP — ПРЫЖОК  •  CROUCH — ПРИСЕСТЬ"
        }
        addMenuButton("СБРОСИТЬ МАТЧ") {
            gameView.queueEvent { renderer.reset() }
            subtitle.text = "МАТЧ СБРОШЕН"
        }
        root.addView(menu, FrameLayout.LayoutParams(-1, -1))
        setContentView(root)

        // Keep secondary controls above the touch surface and hide them outside gameplay.
        root.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
            if (!running) {
                reloadButton.visibility = View.GONE
                weaponButton.visibility = View.GONE
            }
        }
        menu.tag = Pair(reloadButton, weaponButton)
    }

    private fun overlayButton(label: String, action: () -> Unit): Button = Button(this).apply {
        text = label
        textSize = 10f
        setTextColor(Color.WHITE)
        setBackgroundColor(Color.argb(175, 16, 67, 87))
        setOnClickListener { action() }
    }

    private fun addMenuButton(label: String, action: () -> Unit) {
        val button = Button(this).apply {
            text = label
            textSize = 13f
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.rgb(17, 91, 119))
            setOnClickListener { action() }
        }
        val p = LinearLayout.LayoutParams(dp(260), dp(48))
        p.gravity = Gravity.CENTER
        p.bottomMargin = dp(7)
        menu.addView(button, p)
    }

    private fun startGame() {
        // All world mutations run on the GL thread. This also safely waits for
        // onSurfaceCreated when the player taps Start immediately after launch.
        gameView.queueEvent { renderer.setMap(selectedMap) }
        menu.visibility = View.GONE
        input.visibility = View.VISIBLE
        hud.visibility = View.VISIBLE
        pauseButton.visibility = View.VISIBLE
        val controls = menu.tag as Pair<*, *>
        (controls.first as View).visibility = View.VISIBLE
        (controls.second as View).visibility = View.VISIBLE
        running = true
        input.resetInput()
        handler.removeCallbacks(stats)
        handler.post(stats)
    }

    private fun showMenu() {
        running = false
        handler.removeCallbacks(stats)
        menu.visibility = View.VISIBLE
        input.visibility = View.GONE
        hud.visibility = View.GONE
        pauseButton.visibility = View.GONE
        val controls = menu.tag as Pair<*, *>
        (controls.first as View).visibility = View.GONE
        (controls.second as View).visibility = View.GONE
        input.resetInput()
    }

    private fun hideSystemUi() {
        @Suppress("DEPRECATION")
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()
    override fun onResume() { super.onResume(); if (::gameView.isInitialized) gameView.onResume(); hideSystemUi() }
    override fun onPause() { running = false; handler.removeCallbacks(stats); if (::gameView.isInitialized) gameView.onPause(); super.onPause() }

    private inner class InputView : View(this@MainActivity) {
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private var joyPointer = -1
        private var lookPointer = -1
        private var firePointer = -1
        private var jumpPointer = -1
        private var crouchPointer = -1
        private var joyX = 0f
        private var joyY = 0f
        private var joyBaseX = 0f
        private var joyBaseY = 0f
        private var lookLastX = 0f
        private var lookLastY = 0f
        private var mx = 0f
        private var my = 0f
        private var lx = 0f
        private var ly = 0f
        private var fire = false
        private var jump = false
        private var crouch = false

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            val radius = dp(60).toFloat()
            val bx = dp(100).toFloat()
            val by = height - dp(104).toFloat()
            paint.color = Color.argb(58, 170, 210, 230)
            canvas.drawCircle(bx, by, radius, paint)
            paint.color = Color.argb(115, 30, 170, 215)
            canvas.drawCircle(if (joyPointer >= 0) joyX else bx, if (joyPointer >= 0) joyY else by, dp(26).toFloat(), paint)
            val fx = width - dp(92).toFloat()
            val fy = height - dp(100).toFloat()
            paint.color = if (fire) Color.argb(205, 210, 65, 55) else Color.argb(115, 210, 75, 65)
            canvas.drawCircle(fx, fy, dp(47).toFloat(), paint)
            paint.color = Color.WHITE
            paint.textSize = dp(13).toFloat()
            paint.typeface = Typeface.DEFAULT_BOLD
            canvas.drawText("FIRE", fx - dp(16), fy + dp(5), paint)
            val jx = width - dp(92).toFloat()
            val jy = height - dp(220).toFloat()
            paint.color = if (jump) Color.argb(180, 60, 190, 130) else Color.argb(95, 70, 170, 140)
            canvas.drawCircle(jx, jy, dp(35).toFloat(), paint)
            paint.color = Color.WHITE
            canvas.drawText("JUMP", jx - dp(19), jy + dp(5), paint)
            val cx = width - dp(92).toFloat()
            val cy = height - dp(315).toFloat()
            paint.color = if (crouch) Color.argb(180, 60, 150, 190) else Color.argb(90, 70, 130, 170)
            canvas.drawCircle(cx, cy, dp(30).toFloat(), paint)
            paint.color = Color.WHITE
            canvas.drawText("CROUCH", cx - dp(27), cy + dp(4), paint)
            paint.color = Color.argb(130, 255, 255, 255)
            canvas.drawCircle(width / 2f, height / 2f, dp(4).toFloat(), paint)
        }

        override fun onTouchEvent(event: MotionEvent): Boolean {
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                    val i = event.actionIndex
                    val x = event.getX(i); val y = event.getY(i); val id = event.getPointerId(i)
                    when {
                        x < width * .42f && y > height * .48f && joyPointer == -1 -> { joyPointer = id; joyBaseX = x; joyBaseY = y; joyX = x; joyY = y }
                        x > width * .78f && y > height * .76f && firePointer == -1 -> { firePointer = id; fire = true }
                        x > width * .78f && y > height * .48f && y <= height * .76f -> { jumpPointer = id; jump = true }
                        x > width * .78f && y > height * .30f && y <= height * .48f -> { crouchPointer = id; crouch = true }
                        lookPointer == -1 -> { lookPointer = id; lookLastX = x; lookLastY = y }
                    }
                }
                MotionEvent.ACTION_MOVE -> for (i in 0 until event.pointerCount) {
                    val id = event.getPointerId(i)
                    if (id == joyPointer) {
                        val dx = event.getX(i) - joyBaseX; val dy = event.getY(i) - joyBaseY
                        val max = dp(55).toFloat(); val len = sqrt(dx * dx + dy * dy).coerceAtLeast(1f)
                        val scale = min(1f, max / len); joyX = joyBaseX + dx * scale; joyY = joyBaseY + dy * scale
                        mx = (dx / max).coerceIn(-1f, 1f); my = (-dy / max).coerceIn(-1f, 1f)
                    } else if (id == lookPointer) {
                        val x = event.getX(i); val y = event.getY(i)
                        lx += x - lookLastX; ly += y - lookLastY; lookLastX = x; lookLastY = y
                    }
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                    val i = event.actionIndex; val id = event.getPointerId(i)
                    if (id == joyPointer) { joyPointer = -1; mx = 0f; my = 0f }
                    if (id == lookPointer) lookPointer = -1
                    if (id == firePointer) { firePointer = -1; fire = false }
                    if (id == jumpPointer) { jumpPointer = -1; jump = false }
                    if (id == crouchPointer) { crouchPointer = -1; crouch = false }
                    if (event.actionMasked == MotionEvent.ACTION_CANCEL) { joyPointer=-1;lookPointer=-1;firePointer=-1;jumpPointer=-1;crouchPointer=-1;mx=0f;my=0f;fire=false;jump=false;crouch=false }
                }
            }
            renderer.setInput(mx, my, lx, ly, fire, jump, crouch)
            lx = 0f; ly = 0f
            invalidate()
            return true
        }

        fun resetInput() { joyPointer=-1;lookPointer=-1;firePointer=-1;jumpPointer=-1;crouchPointer=-1;mx=0f;my=0f;lx=0f;ly=0f;fire=false;jump=false;crouch=false;renderer.setInput(0f,0f,0f,0f,false,false,false);invalidate() }
    }
}

internal class ZeroRenderer : GLSurfaceView.Renderer {
    override fun onSurfaceCreated(gl: javax.microedition.khronos.opengles.GL10?, config: javax.microedition.khronos.egl.EGLConfig?) { nativeInit() }
    override fun onSurfaceChanged(gl: javax.microedition.khronos.opengles.GL10?, width: Int, height: Int) { nativeResize(width, height) }
    override fun onDrawFrame(gl: javax.microedition.khronos.opengles.GL10?) { nativeRender() }
    fun setInput(mx:Float,my:Float,lx:Float,ly:Float,fire:Boolean,jump:Boolean,crouch:Boolean){nativeInput(mx,my,lx,ly,fire,jump,crouch)}
    fun reset(){nativeReset()}; fun setMap(id:Int){nativeSetMap(id)}; fun reload(){nativeReload()}
    fun nextWeapon(){nativeWeapon((nativeGetWeapon()+1)%3)}
    fun kills()=nativeGetKills();fun health()=nativeGetHealth();fun ammo()=nativeGetAmmo();fun reserve()=nativeGetReserve();fun weapon()=nativeGetWeapon()
    external fun nativeInit(); external fun nativeResize(width:Int,height:Int); external fun nativeRender()
    external fun nativeInput(mx:Float,my:Float,lx:Float,ly:Float,fire:Boolean,jump:Boolean,crouch:Boolean)
    external fun nativeReset(); external fun nativeSetMap(id:Int); external fun nativeReload(); external fun nativeWeapon(id:Int)
    external fun nativeGetKills():Int; external fun nativeGetHealth():Int; external fun nativeGetAmmo():Int; external fun nativeGetReserve():Int; external fun nativeGetWeapon():Int
    companion object { init { System.loadLibrary("zero_engine") } }
}
