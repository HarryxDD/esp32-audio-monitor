package com.example.audiomonitor

import android.Manifest
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import com.github.mikephil.charting.charts.LineChart
import com.github.mikephil.charting.components.Description
import com.github.mikephil.charting.data.Entry
import com.github.mikephil.charting.data.LineData
import com.github.mikephil.charting.data.LineDataSet
import com.google.android.exoplayer2.ExoPlayer
import com.google.android.exoplayer2.MediaItem
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import okhttp3.OkHttpClient
import okhttp3.Request
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.io.IOException

class MainActivity : AppCompatActivity() {
	private val httpClient: OkHttpClient = OkHttpClient()
	private var exoPlayer: ExoPlayer? = null
	private var recordedFile: File? = null
	private val uiScope = CoroutineScope(Dispatchers.Main + Job())
	private var rmsJob: Job? = null

	override fun onCreate(savedInstanceState: Bundle?) {
		super.onCreate(savedInstanceState)
		setContentView(R.layout.activity_main)

		val ipInput = findViewById<EditText>(R.id.ipInput)
		val portInput = findViewById<EditText>(R.id.portInput)
		val pingButton = findViewById<Button>(R.id.pingButton)
		val streamButton = findViewById<Button>(R.id.streamButton)
		val recordButton = findViewById<Button>(R.id.recordButton)
		val stopRecordButton = findViewById<Button>(R.id.stopRecordButton)
		val downloadButton = findViewById<Button>(R.id.downloadButton)
		val playLocalButton = findViewById<Button>(R.id.playLocalButton)
		val statusText = findViewById<TextView>(R.id.statusText)
		val rmsChart = findViewById<LineChart>(R.id.rmsChart)

		exoPlayer = ExoPlayer.Builder(this).build()
		setupChart(rmsChart)

		pingButton.setOnClickListener {
			val host = ipInput.text.toString().trim()
			val port = portInput.text.toString().trim().ifEmpty { "80" }
			if (host.isEmpty()) {
				statusText.text = "Status: Enter IP"
				return@setOnClickListener
			}
			val url = "http://$host:$port/ping"
			uiScope.launch(Dispatchers.IO) {
				try {
					val req = Request.Builder().url(url).get().build()
					val resp = httpClient.newCall(req).execute()
					val body = resp.body?.string() ?: ""
					launch(Dispatchers.Main) {
						statusText.text = "Status: ${resp.code} ${if (resp.isSuccessful) "OK" else "Fail"} ${body}"
					}
				} catch (e: IOException) {
					launch(Dispatchers.Main) {
						statusText.text = "Status: Error ${e.message}"
					}
				}
			}
		}

		streamButton.setOnClickListener {
			val host = ipInput.text.toString().trim()
			val port = portInput.text.toString().trim().ifEmpty { "80" }
			if (host.isEmpty()) {
				statusText.text = "Status: Enter IP"
				return@setOnClickListener
			}
			val url = "http://$host:$port/audio"
			playWithExo(Uri.parse(url), statusText, "Streaming test tone")
		}

		recordButton.setOnClickListener {
			val host = ipInput.text.toString().trim()
			val port = portInput.text.toString().trim().ifEmpty { "80" }
			if (host.isEmpty()) {
				statusText.text = "Status: Enter IP"
				return@setOnClickListener
			}
			val url = "http://$host:$port/record/start?ms=5000"
			uiScope.launch(Dispatchers.IO) {
				try {
					val resp = httpClient.newCall(Request.Builder().url(url).get().build()).execute()
					val body = resp.body?.string() ?: ""
					launch(Dispatchers.Main) { statusText.text = "Status: ${resp.code} ${if (resp.isSuccessful) "Recording" else "Failed"} ${body}" }
				} catch (e: Exception) {
					launch(Dispatchers.Main) { statusText.text = "Status: ${e.message}" }
				}
			}
		}

		stopRecordButton.setOnClickListener {
			val host = ipInput.text.toString().trim()
			val port = portInput.text.toString().trim().ifEmpty { "80" }
			if (host.isEmpty()) {
				statusText.text = "Status: Enter IP"
				return@setOnClickListener
			}
			val url = "http://$host:$port/record/stop"
			uiScope.launch(Dispatchers.IO) {
				try {
					val resp = httpClient.newCall(Request.Builder().url(url).get().build()).execute()
					val body = resp.body?.string() ?: ""
					launch(Dispatchers.Main) { statusText.text = "Status: ${resp.code} ${if (resp.isSuccessful) "Stopped" else "Failed"} ${body}" }
				} catch (e: Exception) {
					launch(Dispatchers.Main) { statusText.text = "Status: ${e.message}" }
				}
			}
		}

		downloadButton.setOnClickListener {
			val host = ipInput.text.toString().trim()
			val port = portInput.text.toString().trim().ifEmpty { "80" }
			if (host.isEmpty()) {
				statusText.text = "Status: Enter IP"
				return@setOnClickListener
			}
			val url = "http://$host:$port/record.wav"
			uiScope.launch(Dispatchers.IO) {
				try {
					val resp = httpClient.newCall(Request.Builder().url(url).get().build()).execute()
					if (!resp.isSuccessful) {
						launch(Dispatchers.Main) { statusText.text = "Status: ${resp.code} Failed to download" }
						return@launch
					}
					val file = File.createTempFile("esp32_record_", ".wav", cacheDir)
					resp.body?.byteStream()?.use { input ->
						FileOutputStream(file).use { out ->
							input.copyTo(out)
						}
					}
					recordedFile = file
					launch(Dispatchers.Main) { statusText.text = "Status: Saved ${file.name} to cache" }
				} catch (e: Exception) {
					launch(Dispatchers.Main) { statusText.text = "Status: ${e.message}" }
				}
			}
		}

		playLocalButton.setOnClickListener {
			val file = recordedFile
			if (file == null || !file.exists()) {
				statusText.text = "Status: No cached recording"
				return@setOnClickListener
			}
			playWithExo(Uri.fromFile(file), statusText, "Playing cached recording")
		}

		// Start polling RMS when IP is set
		startRmsPolling(ipInput, portInput, rmsChart)
	}

	private fun playWithExo(uri: Uri, statusText: TextView, playingMsg: String) {
		val player = exoPlayer ?: return
		try {
			player.stop()
			player.clearMediaItems()
			player.setMediaItem(MediaItem.fromUri(uri))
			player.prepare()
			player.playWhenReady = true
			statusText.text = "Status: $playingMsg"
		} catch (e: Exception) {
			statusText.text = "Status: Play error ${e.message}"
		}
	}

	private fun setupChart(chart: LineChart) {
		val dataSet = LineDataSet(mutableListOf(), "RMS")
		dataSet.lineWidth = 2f
		dataSet.setDrawCircles(false)
		dataSet.color = ContextCompat.getColor(this, android.R.color.holo_blue_dark)
		chart.data = LineData(dataSet)
		chart.description = Description().apply { text = "Audio level" }
		chart.setTouchEnabled(false)
	}

	private fun startRmsPolling(ipInput: EditText, portInput: EditText, chart: LineChart) {
		rmsJob?.cancel()
		rmsJob = uiScope.launch(Dispatchers.IO) {
			var x = 0f
			while (isActive) {
				val host = ipInput.text.toString().trim()
				val port = portInput.text.toString().trim().ifEmpty { "80" }
				if (host.isNotEmpty()) {
					val url = "http://$host:$port/rms"
					try {
						val req = Request.Builder().url(url).get().build()
						val resp = httpClient.newCall(req).execute()
						val body = resp.body?.string() ?: ""
						if (resp.isSuccessful && body.isNotEmpty()) {
							val rms = JSONObject(body).optDouble("rms", 0.0).toFloat()
							launch(Dispatchers.Main) {
								val data = chart.data ?: return@launch
								val set = data.getDataSetByIndex(0) as LineDataSet
								set.addEntry(Entry(x, rms))
								data.notifyDataChanged()
								chart.notifyDataSetChanged()
								chart.setVisibleXRangeMaximum(100f)
								chart.moveViewToX(x)
							}
							x += 1f
						}
					} catch (_: Exception) { }
				}
				delay(200)
			}
		}
	}

	private fun hasRecordPermission(): Boolean {
		return ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
	}

	private fun requestRecordPermission() {
		ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.RECORD_AUDIO), 1001)
	}

	override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
		super.onRequestPermissionsResult(requestCode, permissions, grantResults)
		if (requestCode == 1001 && grantResults.isNotEmpty() && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
			// Permission granted
		}
	}

	override fun onDestroy() {
		super.onDestroy()
		exoPlayer?.release()
		exoPlayer = null
		rmsJob?.cancel()
	}
} 