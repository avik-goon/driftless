package com.driftless.audio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.driftless.audio.nativeengine.TelemetrySnapshot
import kotlin.math.ceil

// About 30 seconds at the service's 500 ms reporting interval.
private const val WindowSize = 60

internal fun MutableList<TelemetrySnapshot>.record(sample: TelemetrySnapshot) {
    if (size == WindowSize) removeAt(0)
    add(sample)
}

internal fun List<TelemetrySnapshot>.chartCeiling(): Float =
    ceil(maxOfOrNull { maxOf(it.rttMs, it.jitterMs) }?.coerceAtLeast(10f) ?: 10f)

@Composable
internal fun LinkHistory(snapshot: TelemetrySnapshot) {
    val history = remember { mutableStateListOf<TelemetrySnapshot>() }
    LaunchedEffect(snapshot) {
        history.record(snapshot)
    }

    val samples = history.toList()
    val ceiling = samples.chartCeiling()
    Row(
        modifier = Modifier.fillMaxWidth().padding(top = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("RTT", color = DriftlessColors.Periwinkle, fontSize = 12.sp)
        Text("Jitter", color = DriftlessColors.Cyan, fontSize = 12.sp)
        Text("0–${ceiling.toInt()} ms", color = DriftlessColors.TextSecondary, fontSize = 12.sp)
    }
    Canvas(Modifier.fillMaxWidth().padding(vertical = 6.dp).height(56.dp)) {
        val inset = 2.dp.toPx()
        val step = (size.width - 2 * inset) / (WindowSize - 1)
        val baseline = size.height - inset
        val scale = (baseline - inset) / ceiling
        for (y in listOf(inset, center.y, baseline)) {
            drawLine(DriftlessColors.BorderActive, Offset(0f, y), Offset(size.width, y))
        }

        fun trace(color: Color, value: (TelemetrySnapshot) -> Float) {
            var previous: Offset? = null
            samples.forEachIndexed { index, sample ->
                val x = size.width - inset - (samples.lastIndex - index) * step
                val point = Offset(x, baseline - value(sample) * scale)
                previous?.let { drawLine(color, it, point, 2.dp.toPx(), StrokeCap.Round) }
                previous = point
            }
            previous?.let { drawCircle(color, 2.dp.toPx(), it) }
        }

        trace(DriftlessColors.Periwinkle) { it.rttMs }
        trace(DriftlessColors.Cyan) { it.jitterMs }
    }
}
