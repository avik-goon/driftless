package com.driftless.audio.ui

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Computer
import androidx.compose.material.icons.rounded.Mic
import androidx.compose.material.icons.rounded.MicOff
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.QrCodeScanner
import androidx.compose.material.icons.rounded.SignalWifiBad
import androidx.compose.material.icons.rounded.Stop
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.driftless.audio.network.DiscoveredPc
import com.driftless.audio.network.SavedHost
import com.driftless.audio.permissions.ReadinessState
import com.driftless.audio.service.BridgeUiState

private data class HostEntryUi(
    val name: String,
    val lanIp: String,
    val tailscaleIp: String,
    val port: Int,
    val tokenHex: String,
    val isLiveOnWifi: Boolean,
)

@Composable
fun HomeScreen(
    uiState: BridgeUiState,
    readiness: ReadinessState,
    discoveredPcs: List<DiscoveredPc>,
    discoveryError: String?,
    savedHosts: List<SavedHost>,
    hostIp: String,
    portText: String,
    tokenHex: String,
    targetBufferMs: Int,
    micEnabled: Boolean,
    micMuted: Boolean,
    micBoostMode: Int,
    onHostIpChange: (String) -> Unit,
    onPortChange: (String) -> Unit,
    onTokenChange: (String) -> Unit,
    onBufferMsChange: (Int) -> Unit,
    onMicToggle: (Boolean) -> Unit,
    onMicMuteToggle: () -> Unit,
    onMicBoostChange: (Int) -> Unit,
    onConnectToggle: () -> Unit,
    onScanQr: () -> Unit,
    onSelectHostPreset: (ip: String, port: Int, token: String) -> Unit,
    onRequestBatteryUnrestricted: () -> Unit,
    onRequestNotifications: () -> Unit,
    onOpenBluetoothSettings: () -> Unit,
) {
    val haptics = LocalHapticFeedback.current
    val focusManager = LocalFocusManager.current

    // Merge live Wi-Fi discoveries and saved PCs without duplicates
    val unifiedHosts = remember(discoveredPcs, savedHosts) {
        val list = mutableListOf<HostEntryUi>()
        val seenIps = HashSet<String>()
        for (pc in discoveredPcs) {
            if (pc.lanIp.isNotBlank()) seenIps.add(pc.lanIp)
            if (pc.tailscaleIp.isNotBlank()) seenIps.add(pc.tailscaleIp)
            list.add(
                HostEntryUi(
                    name = pc.hostname,
                    lanIp = pc.lanIp,
                    tailscaleIp = pc.tailscaleIp,
                    port = pc.port,
                    tokenHex = pc.tokenHex,
                    isLiveOnWifi = true,
                )
            )
        }
        for (saved in savedHosts) {
            val dup = (saved.lanIp.isNotBlank() && saved.lanIp in seenIps) ||
                (saved.tailscaleIp.isNotBlank() && saved.tailscaleIp in seenIps)
            if (!dup) {
                list.add(
                    HostEntryUi(
                        name = saved.name,
                        lanIp = saved.lanIp,
                        tailscaleIp = saved.tailscaleIp,
                        port = saved.port,
                        tokenHex = saved.tokenHex,
                        isLiveOnWifi = false,
                    )
                )
            }
        }
        list
    }

    Scaffold(
        containerColor = DriftlessColors.Background,
        contentWindowInsets = WindowInsets(0, 0, 0, 0),
        topBar = {
            DriftlessTopHeader(
                isStreaming = uiState.running,
                isConnected = uiState.telemetry.connected,
                poorSignal = uiState.telemetry.poorSignal,
                readiness = readiness,
                onRequestBatteryUnrestricted = onRequestBatteryUnrestricted,
                onRequestNotifications = onRequestNotifications,
                onOpenBluetoothSettings = onOpenBluetoothSettings,
            )
        },
        bottomBar = {
            ConnectBottomDock(
                running = uiState.running,
                canConnect = hostIp.isNotBlank(),
                onConnectToggle = {
                    focusManager.clearFocus()
                    haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                    onConnectToggle()
                },
            )
        },
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 14.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            // Poor-Signal Warning Banner
            AnimatedVisibility(
                visible = uiState.running && uiState.telemetry.poorSignal,
                enter = fadeIn(tween(200)) + expandVertically(spring(stiffness = Spring.StiffnessMediumLow)),
                exit = fadeOut(tween(150)) + shrinkVertically(spring(stiffness = Spring.StiffnessMediumLow)),
            ) {
                Card(
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(18.dp),
                    colors = CardDefaults.cardColors(
                        containerColor = DriftlessColors.Crimson.copy(alpha = 0.14f),
                    ),
                    border = BorderStroke(1.dp, DriftlessColors.Crimson.copy(alpha = 0.7f)),
                ) {
                    Row(
                        modifier = Modifier.padding(14.dp),
                        verticalAlignment = Alignment.Top,
                    ) {
                        Icon(
                            imageVector = Icons.Rounded.SignalWifiBad,
                            contentDescription = null,
                            tint = DriftlessColors.Crimson,
                            modifier = Modifier.size(22.dp),
                        )
                        Spacer(Modifier.width(10.dp))
                        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            Text(
                                text = "Weak Connection — Auto-Compensating",
                                color = DriftlessColors.Crimson,
                                fontWeight = FontWeight.Bold,
                                fontSize = 13.sp,
                            )
                            Text(
                                text = "Loss ${"%.1f".format(uiState.telemetry.lossPct)}% · Jitter ${"%.1f".format(uiState.telemetry.jitterMs)} ms. Adaptive buffer (${uiState.telemetry.targetBufferMs} ms) & Opus FEC active.",
                                color = DriftlessColors.TextSecondary,
                                fontSize = 12.sp,
                                lineHeight = 16.sp,
                            )
                        }
                    }
                }
            }

            // Error Notice Banner
            AnimatedVisibility(
                visible = !uiState.errorMessage.isNullOrBlank(),
                enter = fadeIn(tween(200)) + expandVertically(),
                exit = fadeOut(tween(150)) + shrinkVertically(),
            ) {
                Card(
                    modifier = Modifier.fillMaxWidth(),
                    shape = RoundedCornerShape(16.dp),
                    colors = CardDefaults.cardColors(
                        containerColor = DriftlessColors.Amber.copy(alpha = 0.13f),
                    ),
                    border = BorderStroke(1.dp, DriftlessColors.Amber.copy(alpha = 0.65f)),
                ) {
                    Text(
                        text = uiState.errorMessage.orEmpty(),
                        color = DriftlessColors.TextPrimary,
                        fontSize = 12.sp,
                        lineHeight = 17.sp,
                        modifier = Modifier.padding(13.dp),
                    )
                }
            }

            // 1. Link Health Card
            LinkHealthCard(
                uiState = uiState,
                targetBufferMs = targetBufferMs,
            )

            // 2. Available PCs (hidden while actively streaming to spotlight live controls)
            AnimatedVisibility(
                visible = !uiState.running && (unifiedHosts.isNotEmpty() || !discoveryError.isNullOrBlank()),
                enter = fadeIn(tween(200)) + expandVertically(spring(stiffness = Spring.StiffnessMediumLow)),
                exit = fadeOut(tween(150)) + shrinkVertically(spring(stiffness = Spring.StiffnessMediumLow)),
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(horizontal = 2.dp),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            text = "Available PCs",
                            fontSize = 13.sp,
                            fontWeight = FontWeight.SemiBold,
                            color = DriftlessColors.TextSecondary,
                        )
                        val wifiCount = unifiedHosts.count { it.isLiveOnWifi }
                        if (wifiCount > 0) {
                            Text(
                                text = "● $wifiCount on Wi-Fi",
                                fontSize = 12.sp,
                                fontWeight = FontWeight.Medium,
                                color = DriftlessColors.Emerald,
                            )
                        }
                    }

                    if (!discoveryError.isNullOrBlank()) {
                        Text(
                            text = "LAN discovery inactive ($discoveryError) — enter IP or scan QR.",
                            fontSize = 11.sp,
                            color = DriftlessColors.TextMuted,
                        )
                    }

                    for (host in unifiedHosts) {
                        HostSelectionCard(
                            host = host,
                            selectedIp = hostIp.trim(),
                            onSelectIp = { ip ->
                                haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                onSelectHostPreset(ip, host.port, host.tokenHex)
                            },
                        )
                    }
                }
            }

            // 3. Unified PC Destination, Latency Cap & Phone Mic Card
            Card(
                modifier = Modifier
                    .fillMaxWidth()
                    .animateContentSize(
                        animationSpec = spring(
                            dampingRatio = Spring.DampingRatioNoBouncy,
                            stiffness = Spring.StiffnessMediumLow,
                        )
                    ),
                shape = RoundedCornerShape(20.dp),
                colors = CardDefaults.cardColors(containerColor = DriftlessColors.Surface),
                border = BorderStroke(1.dp, DriftlessColors.BorderSubtle),
            ) {
                Column(
                    modifier = Modifier.padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp),
                ) {
                    if (!uiState.running) {
                        // Destination Header + Scan QR Pill
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                text = "PC destination",
                                fontSize = 15.sp,
                                fontWeight = FontWeight.SemiBold,
                                color = DriftlessColors.TextPrimary,
                            )
                            val qrInteraction = remember { MutableInteractionSource() }
                            Surface(
                                shape = CircleShape,
                                color = DriftlessColors.SurfaceElevated,
                                modifier = Modifier
                                    .springPressScale(qrInteraction, pressedScale = 0.95f)
                                    .clip(CircleShape)
                                    .clickable(
                                        interactionSource = qrInteraction,
                                        indication = null,
                                    ) {
                                        haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        onScanQr()
                                    },
                            ) {
                                Row(
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 7.dp),
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                                ) {
                                    Icon(
                                        imageVector = Icons.Rounded.QrCodeScanner,
                                        contentDescription = null,
                                        tint = DriftlessColors.PeriwinkleSoft,
                                        modifier = Modifier.size(15.dp),
                                    )
                                    Text(
                                        text = "Scan QR",
                                        fontSize = 12.sp,
                                        fontWeight = FontWeight.SemiBold,
                                        color = DriftlessColors.PeriwinkleSoft,
                                    )
                                }
                            }
                        }

                        TonalInputWell(
                            label = "PC address",
                            value = hostIp,
                            onValueChange = onHostIpChange,
                            placeholder = "LAN or Tailscale IP (e.g. 100.90.11.42)",
                            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Next),
                        )

                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(10.dp),
                        ) {
                            TonalInputWell(
                                label = "Port",
                                value = portText,
                                onValueChange = onPortChange,
                                placeholder = "48500",
                                monospace = true,
                                keyboardOptions = KeyboardOptions(
                                    keyboardType = KeyboardType.Number,
                                    imeAction = ImeAction.Next,
                                ),
                                modifier = Modifier.weight(0.34f),
                            )
                            TonalInputWell(
                                label = "Session token",
                                value = tokenHex,
                                onValueChange = onTokenChange,
                                placeholder = "Hex token",
                                monospace = true,
                                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                                keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
                                modifier = Modifier.weight(0.66f),
                            )
                        }
                    } else {
                        // Compact locked endpoint strip during active stream
                        Surface(
                            shape = RoundedCornerShape(14.dp),
                            color = DriftlessColors.SurfaceAlt,
                            modifier = Modifier.fillMaxWidth(),
                        ) {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                horizontalArrangement = Arrangement.SpaceBetween,
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        text = "Locked destination",
                                        fontSize = 11.sp,
                                        color = DriftlessColors.TextMuted,
                                    )
                                    Text(
                                        text = "${hostIp.trim()}:${portText.ifBlank { "48500" }}",
                                        fontSize = 13.sp,
                                        fontFamily = FontFamily.Monospace,
                                        fontWeight = FontWeight.SemiBold,
                                        color = DriftlessColors.TextPrimary,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis,
                                    )
                                }
                                Surface(
                                    shape = CircleShape,
                                    color = DriftlessColors.Emerald.copy(alpha = 0.14f),
                                ) {
                                    Text(
                                        text = "Active",
                                        fontSize = 11.sp,
                                        fontWeight = FontWeight.Bold,
                                        color = DriftlessColors.Emerald,
                                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp),
                                    )
                                }
                            }
                        }
                    }

                    HorizontalDivider(thickness = 1.dp, color = DriftlessColors.BorderSubtle)

                    // Latency Cap Segmented Pills
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                text = "Latency cap",
                                fontSize = 13.sp,
                                fontWeight = FontWeight.SemiBold,
                                color = DriftlessColors.TextPrimary,
                            )
                            Text(
                                text = "Drop-over-delay",
                                fontSize = 12.sp,
                                color = DriftlessColors.TextMuted,
                            )
                        }

                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                        ) {
                            val options = listOf(
                                Triple(10, "10 ms", "Ultra"),
                                Triple(15, "15 ms", "Strict"),
                                Triple(20, "20 ms", null),
                                Triple(30, "30 ms", null),
                            )
                            for ((ms, title, sub) in options) {
                                val selected = targetBufferMs == ms
                                val bg by animateColorAsState(
                                    targetValue = if (selected) DriftlessColors.Periwinkle else DriftlessColors.SurfaceAlt,
                                    animationSpec = tween(200),
                                    label = "latBg",
                                )
                                val fg by animateColorAsState(
                                    targetValue = if (selected) DriftlessColors.AccentInk else DriftlessColors.TextPrimary,
                                    animationSpec = tween(200),
                                    label = "latFg",
                                )
                                val interaction = remember { MutableInteractionSource() }

                                Surface(
                                    shape = RoundedCornerShape(14.dp),
                                    color = bg,
                                    modifier = Modifier
                                        .weight(1f)
                                        .height(50.dp)
                                        .springPressScale(interaction, pressedScale = 0.94f)
                                        .clip(RoundedCornerShape(14.dp))
                                        .clickable(
                                            interactionSource = interaction,
                                            indication = null,
                                        ) {
                                            haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            onBufferMsChange(ms)
                                        },
                                ) {
                                    Column(
                                        modifier = Modifier.fillMaxSize(),
                                        horizontalAlignment = Alignment.CenterHorizontally,
                                        verticalArrangement = Arrangement.Center,
                                    ) {
                                        Text(
                                            text = title,
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.Bold,
                                            color = fg,
                                        )
                                        if (sub != null) {
                                            Text(
                                                text = sub,
                                                fontSize = 10.sp,
                                                color = fg.copy(alpha = 0.8f),
                                            )
                                        }
                                    }
                                }
                            }
                        }

                        val hintText = when (targetBufferMs) {
                            10 -> "Lowest lag — best with strong 5 GHz Wi-Fi close to router."
                            15 -> "Balanced low-lag for 5 GHz Wi-Fi gaming & video."
                            20 -> "Smooth cushion for busy Wi-Fi or across rooms."
                            else -> "Extra jitter protection for Tailscale or weak Wi-Fi."
                        }
                        Text(
                            text = hintText,
                            fontSize = 11.sp,
                            color = DriftlessColors.TextMuted,
                        )
                    }

                    HorizontalDivider(thickness = 1.dp, color = DriftlessColors.BorderSubtle)

                    // Phone Mic -> PC Virtual Mic Section
                    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween,
                        ) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                modifier = Modifier.weight(1f),
                            ) {
                                Icon(
                                    imageVector = if (micEnabled && !micMuted) Icons.Rounded.Mic else Icons.Rounded.MicOff,
                                    contentDescription = null,
                                    tint = when {
                                        micEnabled && micMuted -> DriftlessColors.Amber
                                        micEnabled -> DriftlessColors.Emerald
                                        else -> DriftlessColors.TextMuted
                                    },
                                    modifier = Modifier.size(20.dp),
                                )
                                Spacer(Modifier.width(10.dp))
                                Column {
                                    Text(
                                        text = "Phone mic to PC",
                                        fontWeight = FontWeight.SemiBold,
                                        fontSize = 14.sp,
                                        color = DriftlessColors.TextPrimary,
                                    )
                                    Text(
                                        text = "Use phone mic & keep headset A2DP stereo",
                                        fontSize = 11.sp,
                                        color = DriftlessColors.TextMuted,
                                    )
                                }
                            }
                            Spacer(Modifier.width(8.dp))
                            Switch(
                                checked = micEnabled,
                                onCheckedChange = {
                                    haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                    onMicToggle(it)
                                },
                                colors = SwitchDefaults.colors(
                                    checkedThumbColor = Color(0xFF071A12),
                                    checkedTrackColor = DriftlessColors.Emerald,
                                    uncheckedThumbColor = DriftlessColors.TextMuted,
                                    uncheckedTrackColor = DriftlessColors.SurfaceElevated,
                                    uncheckedBorderColor = Color.Transparent,
                                ),
                            )
                        }

                        AnimatedVisibility(
                            visible = micEnabled,
                            enter = fadeIn(tween(180)) + expandVertically(spring(stiffness = Spring.StiffnessMediumLow)),
                            exit = fadeOut(tween(140)) + shrinkVertically(spring(stiffness = Spring.StiffnessMediumLow)),
                        ) {
                            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                                ) {
                                    MicVuSpectrum(
                                        levelPct = uiState.telemetry.micLevelPct,
                                        muted = micMuted,
                                        modifier = Modifier.weight(1f),
                                    )
                                    val muteBg by animateColorAsState(
                                        targetValue = if (micMuted) {
                                            DriftlessColors.Amber.copy(alpha = 0.22f)
                                        } else {
                                            DriftlessColors.SurfaceElevated
                                        },
                                        animationSpec = tween(180),
                                        label = "muteBg",
                                    )
                                    Surface(
                                        shape = RoundedCornerShape(12.dp),
                                        color = muteBg,
                                        modifier = Modifier
                                            .height(34.dp)
                                            .clip(RoundedCornerShape(12.dp))
                                            .clickable {
                                                haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                                onMicMuteToggle()
                                            },
                                    ) {
                                        Box(
                                            contentAlignment = Alignment.Center,
                                            modifier = Modifier.padding(horizontal = 14.dp),
                                        ) {
                                            Text(
                                                text = if (micMuted) "Unmute" else "Mute",
                                                fontSize = 12.sp,
                                                fontWeight = FontWeight.Bold,
                                                color = if (micMuted) DriftlessColors.Amber else DriftlessColors.TextPrimary,
                                            )
                                        }
                                    }
                                }

                                Text(
                                    text = "Vocal Boost (HPF + Presence + AGC + Limiter)",
                                    fontSize = 11.sp,
                                    color = DriftlessColors.TextMuted,
                                )
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                                ) {
                                    listOf(0 to "Natural", 1 to "Clear", 2 to "Far-Field").forEach { (mode, lbl) ->
                                        val active = micBoostMode == mode
                                        val bg by animateColorAsState(
                                            targetValue = if (active) DriftlessColors.Emerald else DriftlessColors.SurfaceAlt,
                                            animationSpec = tween(180),
                                            label = "boostBg",
                                        )
                                        val fg by animateColorAsState(
                                            targetValue = if (active) Color(0xFF071A12) else DriftlessColors.TextMuted,
                                            animationSpec = tween(180),
                                            label = "boostFg",
                                        )
                                        Surface(
                                            shape = RoundedCornerShape(12.dp),
                                            color = bg,
                                            modifier = Modifier
                                                .weight(1f)
                                                .height(34.dp)
                                                .clip(RoundedCornerShape(12.dp))
                                                .clickable {
                                                    haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                                    onMicBoostChange(mode)
                                                },
                                        ) {
                                            Box(contentAlignment = Alignment.Center) {
                                                Text(
                                                    text = lbl,
                                                    fontSize = 12.sp,
                                                    fontWeight = FontWeight.SemiBold,
                                                    color = fg,
                                                )
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Spacer(Modifier.height(4.dp))
        }
    }
}

@Composable
private fun LinkHealthCard(
    uiState: BridgeUiState,
    targetBufferMs: Int,
) {
    val badgeBg by animateColorAsState(
        targetValue = when {
            !uiState.running -> DriftlessColors.SurfaceAlt
            uiState.telemetry.poorSignal -> DriftlessColors.Crimson.copy(alpha = 0.16f)
            uiState.telemetry.connected -> DriftlessColors.Emerald.copy(alpha = 0.16f)
            else -> DriftlessColors.Periwinkle.copy(alpha = 0.16f)
        },
        animationSpec = tween(250),
        label = "healthBadgeBg",
    )
    val badgeFg by animateColorAsState(
        targetValue = when {
            !uiState.running -> DriftlessColors.TextMuted
            uiState.telemetry.poorSignal -> DriftlessColors.Crimson
            uiState.telemetry.connected -> DriftlessColors.Emerald
            else -> DriftlessColors.Periwinkle
        },
        animationSpec = tween(250),
        label = "healthBadgeFg",
    )

    Card(
        modifier = Modifier
            .fillMaxWidth()
            .animateContentSize(spring(stiffness = Spring.StiffnessMediumLow)),
        shape = RoundedCornerShape(20.dp),
        colors = CardDefaults.cardColors(containerColor = DriftlessColors.Surface),
        border = BorderStroke(
            width = 1.dp,
            color = if (uiState.running && uiState.telemetry.connected && !uiState.telemetry.poorSignal) {
                DriftlessColors.Emerald.copy(alpha = 0.25f)
            } else {
                DriftlessColors.BorderSubtle
            },
        ),
    ) {
        Column(modifier = Modifier.padding(16.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "Link health",
                    fontWeight = FontWeight.SemiBold,
                    fontSize = 15.sp,
                    color = DriftlessColors.TextPrimary,
                )
                Surface(
                    shape = CircleShape,
                    color = badgeBg,
                ) {
                    Text(
                        text = if (uiState.running) uiState.statusMessage else "Disconnected",
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = badgeFg,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 5.dp),
                    )
                }
            }

            Spacer(Modifier.height(14.dp))

            val effBuf = if (uiState.telemetry.connected) uiState.telemetry.targetBufferMs else targetBufferMs
            val bufLabel = if (effBuf > targetBufferMs) {
                "${uiState.telemetry.bufferFillMs}/${effBuf} ms*"
            } else {
                "${uiState.telemetry.bufferFillMs}/$targetBufferMs ms"
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                MetricColumn(
                    label = "RTT",
                    value = "${"%.1f".format(uiState.telemetry.rttMs)} ms",
                    valueColor = when {
                        !uiState.running -> DriftlessColors.TextPrimary
                        uiState.telemetry.rttMs >= 35f -> DriftlessColors.Amber
                        else -> DriftlessColors.TextPrimary
                    },
                    modifier = Modifier.weight(1f),
                )
                MetricColumn(
                    label = "Jitter",
                    value = "${"%.1f".format(uiState.telemetry.jitterMs)} ms",
                    valueColor = when {
                        !uiState.running -> DriftlessColors.TextPrimary
                        uiState.telemetry.jitterMs >= 15f -> DriftlessColors.Crimson
                        uiState.telemetry.jitterMs >= 6f -> DriftlessColors.Amber
                        else -> DriftlessColors.TextPrimary
                    },
                    modifier = Modifier.weight(1f),
                )
                MetricColumn(
                    label = "Loss",
                    value = "${"%.1f".format(uiState.telemetry.lossPct)}%",
                    valueColor = when {
                        !uiState.running -> DriftlessColors.TextPrimary
                        uiState.telemetry.lossPct >= 2.5f -> DriftlessColors.Crimson
                        uiState.telemetry.lossPct > 0.2f -> DriftlessColors.Amber
                        else -> DriftlessColors.TextPrimary
                    },
                    modifier = Modifier.weight(1f),
                )
                MetricColumn(
                    label = "Buffer",
                    value = bufLabel,
                    valueColor = DriftlessColors.TextPrimary,
                    modifier = Modifier.weight(1f),
                )
            }

            if (uiState.running && uiState.telemetry.connected) {
                LinkHistory(uiState.telemetry)
            }

            AnimatedVisibility(
                visible = uiState.running,
                enter = fadeIn(tween(200)) + expandVertically(),
                exit = fadeOut(tween(150)) + shrinkVertically(),
            ) {
                Column(modifier = Modifier.padding(top = 12.dp)) {
                    HorizontalDivider(thickness = 1.dp, color = DriftlessColors.BorderSubtle)
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                    ) {
                        Text(
                            text = "Audio out est: ${"%.1f".format(uiState.telemetry.outputLatencyMs)} ms",
                            fontSize = 11.sp,
                            color = DriftlessColors.TextMuted,
                        )
                        Text(
                            text = "${uiState.telemetry.lateDrops} stale drops",
                            fontSize = 11.sp,
                            color = DriftlessColors.TextMuted,
                        )
                    }
                    Spacer(Modifier.height(7.dp))
                    val rawFrac = if (effBuf > 0) {
                        (uiState.telemetry.bufferFillMs.toFloat() / effBuf.toFloat()).coerceIn(0f, 1f)
                    } else {
                        0f
                    }
                    val animFrac by animateFloatAsState(
                        targetValue = rawFrac,
                        animationSpec = tween(220),
                        label = "bufFill",
                    )
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(6.dp)
                            .clip(CircleShape)
                            .background(DriftlessColors.SurfaceAlt),
                    ) {
                        Box(
                            modifier = Modifier
                                .fillMaxWidth(animFrac.coerceAtLeast(0.03f))
                                .fillMaxHeight()
                                .clip(CircleShape)
                                .background(
                                    Brush.horizontalGradient(
                                        colors = if (uiState.telemetry.poorSignal) {
                                            listOf(DriftlessColors.Amber, DriftlessColors.Crimson)
                                        } else {
                                            listOf(DriftlessColors.Periwinkle, DriftlessColors.Emerald)
                                        }
                                    )
                                ),
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun MetricColumn(
    label: String,
    value: String,
    valueColor: Color,
    modifier: Modifier = Modifier,
) {
    Column(modifier = modifier) {
        Text(
            text = label,
            fontSize = 11.sp,
            color = DriftlessColors.TextMuted,
        )
        Spacer(Modifier.height(3.dp))
        Text(
            text = value,
            style = TabularMetricStyle.copy(color = valueColor),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun HostSelectionCard(
    host: HostEntryUi,
    selectedIp: String,
    onSelectIp: (String) -> Unit,
) {
    val isLanSelected = host.lanIp.isNotBlank() && selectedIp == host.lanIp
    val isTsSelected = host.tailscaleIp.isNotBlank() && selectedIp == host.tailscaleIp
    val isSelected = isLanSelected || isTsSelected
    val primaryIp = when {
        isTsSelected -> host.tailscaleIp
        host.lanIp.isNotBlank() -> host.lanIp
        else -> host.tailscaleIp
    }

    val borderColor by animateColorAsState(
        targetValue = if (isSelected) DriftlessColors.Periwinkle.copy(alpha = 0.65f) else DriftlessColors.BorderSubtle,
        animationSpec = tween(200),
        label = "hostBorder",
    )

    Card(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(18.dp))
            .clickable {
                if (primaryIp.isNotBlank()) onSelectIp(primaryIp)
            },
        shape = RoundedCornerShape(18.dp),
        colors = CardDefaults.cardColors(containerColor = DriftlessColors.Surface),
        border = BorderStroke(1.dp, borderColor),
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 14.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.weight(1f),
            ) {
                Surface(
                    shape = RoundedCornerShape(12.dp),
                    color = DriftlessColors.SurfaceAlt,
                    modifier = Modifier.size(38.dp),
                ) {
                    Box(contentAlignment = Alignment.Center) {
                        Icon(
                            imageVector = if (host.isLiveOnWifi) Icons.Rounded.Wifi else Icons.Rounded.Computer,
                            contentDescription = null,
                            tint = if (isSelected) DriftlessColors.Periwinkle else DriftlessColors.TextSecondary,
                            modifier = Modifier.size(18.dp),
                        )
                    }
                }
                Spacer(Modifier.width(12.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = host.name,
                        fontSize = 14.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = DriftlessColors.TextPrimary,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = primaryIp,
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        color = DriftlessColors.TextMuted,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }

            Spacer(Modifier.width(10.dp))

            if (host.lanIp.isNotBlank() && host.tailscaleIp.isNotBlank()) {
                Surface(
                    shape = RoundedCornerShape(10.dp),
                    color = DriftlessColors.SurfaceAlt,
                ) {
                    Row(modifier = Modifier.padding(3.dp)) {
                        RouteSwitchChip(
                            label = "LAN",
                            selected = isLanSelected,
                            onClick = { onSelectIp(host.lanIp) },
                        )
                        RouteSwitchChip(
                            label = "TS",
                            selected = isTsSelected,
                            onClick = { onSelectIp(host.tailscaleIp) },
                        )
                    }
                }
            } else {
                Surface(
                    shape = RoundedCornerShape(10.dp),
                    color = if (isSelected) {
                        DriftlessColors.Periwinkle.copy(alpha = 0.16f)
                    } else {
                        DriftlessColors.SurfaceAlt
                    },
                ) {
                    Text(
                        text = if (isSelected) "Selected" else "Use",
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = if (isSelected) DriftlessColors.Periwinkle else DriftlessColors.TextSecondary,
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
                    )
                }
            }
        }
    }
}

@Composable
private fun RouteSwitchChip(
    label: String,
    selected: Boolean,
    onClick: () -> Unit,
) {
    val bg by animateColorAsState(
        targetValue = if (selected) DriftlessColors.Periwinkle else Color.Transparent,
        animationSpec = tween(160),
        label = "routeChipBg",
    )
    val fg by animateColorAsState(
        targetValue = if (selected) DriftlessColors.AccentInk else DriftlessColors.TextMuted,
        animationSpec = tween(160),
        label = "routeChipFg",
    )
    Surface(
        shape = RoundedCornerShape(8.dp),
        color = bg,
        modifier = Modifier
            .clip(RoundedCornerShape(8.dp))
            .clickable(onClick = onClick),
    ) {
        Text(
            text = label,
            fontSize = 11.sp,
            fontWeight = FontWeight.Bold,
            color = fg,
            modifier = Modifier.padding(horizontal = 9.dp, vertical = 5.dp),
        )
    }
}

/**
 * Fixed bottom CTA dock keeping "Connect Audio Bridge" anchored in the thumb zone.
 */
@Composable
private fun ConnectBottomDock(
    running: Boolean,
    canConnect: Boolean,
    onConnectToggle: () -> Unit,
) {
    val enabled = running || canConnect
    val interaction = remember { MutableInteractionSource() }
    val containerColor by animateColorAsState(
        targetValue = when {
            running -> DriftlessColors.Crimson
            enabled -> DriftlessColors.Periwinkle
            else -> DriftlessColors.SurfaceElevated
        },
        animationSpec = tween(240),
        label = "ctaBg",
    )
    val contentColor by animateColorAsState(
        targetValue = when {
            running -> Color(0xFF1A0707)
            enabled -> DriftlessColors.AccentInk
            else -> DriftlessColors.TextMuted
        },
        animationSpec = tween(240),
        label = "ctaFg",
    )

    Surface(
        color = DriftlessColors.HeaderScrim,
        modifier = Modifier.fillMaxWidth(),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .navigationBarsPadding()
                .imePadding(),
        ) {
            HorizontalDivider(thickness = 1.dp, color = DriftlessColors.BorderSubtle)
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 16.dp, vertical = 12.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                AnimatedVisibility(
                    visible = !running && !canConnect,
                    enter = fadeIn() + expandVertically(),
                    exit = fadeOut() + shrinkVertically(),
                ) {
                    Text(
                        text = "Enter a PC IP or tap Scan QR to enable bridge",
                        fontSize = 12.sp,
                        color = DriftlessColors.Amber,
                        modifier = Modifier.padding(bottom = 8.dp),
                    )
                }

                Button(
                    onClick = onConnectToggle,
                    enabled = enabled,
                    interactionSource = interaction,
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(54.dp)
                        .springPressScale(interaction, pressedScale = 0.97f),
                    shape = CircleShape,
                    contentPadding = PaddingValues(horizontal = 20.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = containerColor,
                        contentColor = contentColor,
                        disabledContainerColor = DriftlessColors.SurfaceElevated,
                        disabledContentColor = DriftlessColors.TextMuted,
                    ),
                ) {
                    AnimatedContent(
                        targetState = running,
                        transitionSpec = {
                            fadeIn(tween(180)) togetherWith fadeOut(tween(140))
                        },
                        label = "ctaContent",
                    ) { isRunning ->
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.Center,
                        ) {
                            Icon(
                                imageVector = if (isRunning) Icons.Rounded.Stop else Icons.Rounded.PlayArrow,
                                contentDescription = null,
                                modifier = Modifier.size(20.dp),
                            )
                            Spacer(Modifier.width(8.dp))
                            Text(
                                text = if (isRunning) "Disconnect Bridge" else "Connect Audio Bridge",
                                fontSize = 15.sp,
                                fontWeight = FontWeight.Bold,
                            )
                        }
                    }
                }
            }
        }
    }
}
