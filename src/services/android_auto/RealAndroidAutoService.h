/*
 * Project: Crankshaft
 * This file is part of Crankshaft project.
 * Copyright (C) 2025 OpenCarDev Team
 *
 *  Crankshaft is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Crankshaft is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Crankshaft. If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <QList>
#include <QSet>
#include <QThread>
#include <QElapsedTimer>
class QTimer;
#include <boost/asio.hpp>
#include <functional>
#include <memory>

#include "../../hal/multimedia/IAudioMixer.h"
#include "../../hal/multimedia/IVideoDecoder.h"
#include "AndroidAutoService.h"
#include "../../hal/wireless/WirelessAABootstrap.h"
#include "../ibus/IkeText.h"
#include "ProjectionInfo.h"

// Forward declarations
class SessionStore;
class EventBus;
class AudioRouter;
struct libusb_context;
class AAControlEventHandler;
class AAVideoEventHandler;
class AAAudioEventHandler;
class AAInputEventHandler;
class AASensorEventHandler;
class AAMicrophoneEventHandler;
class AABluetoothEventHandler;
class AAWifiProjectionEventHandler;
class AAMediaStatusEventHandler;
class AANavigationEventHandler;
class IWirelessNetworkManager;
class GStreamerWebRtcBridge;

// Forward declarations for AASDK
#ifdef CRANKSHAFT_AASDK_OLD_API
#include <aasdk/USB/IAOAPDevice.hpp>
#endif
namespace aasdk {
namespace usb {
#ifndef CRANKSHAFT_AASDK_OLD_API
class IAOAPDevice;
#endif
class IUSBWrapper;
class IUSBHub;
class IAccessoryModeQueryFactory;
class IAccessoryModeQueryChainFactory;
class IAccessoryModeQueryChain;
}  // namespace usb
namespace messenger {
class IMessenger;
class ICryptor;
}  // namespace messenger
namespace transport {
class ITransport;
}  // namespace transport
namespace tcp {
class TCPWrapper;
}  // namespace tcp
namespace channel {
namespace mediasource {
class IMediaSourceServiceEventHandler;
namespace audio {
class MicrophoneAudioChannel;
}  // namespace audio
}  // namespace mediasource
namespace mediasink {
namespace video {
class IVideoMediaSinkServiceEventHandler;
namespace channel {
class VideoChannel;
}  // namespace channel
}  // namespace video
namespace audio {
class IAudioMediaSinkServiceEventHandler;
namespace channel {
class MediaAudioChannel;
class SystemAudioChannel;
class GuidanceAudioChannel;
class TelephonyAudioChannel;
}  // namespace channel
}  // namespace audio
}  // namespace mediasink
namespace inputsource {
class IInputSourceServiceEventHandler;
class InputSourceService;
}  // namespace inputsource
namespace sensorsource {
class ISensorSourceServiceEventHandler;
class SensorSourceService;
}  // namespace sensorsource
namespace bluetooth {
class IBluetoothServiceEventHandler;
class BluetoothService;
}  // namespace bluetooth
namespace wifiprojection {
class IWifiProjectionServiceEventHandler;
class IWifiProjectionService;
}  // namespace wifiprojection
namespace mediaplaybackstatus {
class MediaPlaybackStatusService;
}  // namespace mediaplaybackstatus
namespace control {
class IControlServiceChannelEventHandler;
class ControlServiceChannel;
}  // namespace control
}  // namespace channel
}  // namespace aasdk

namespace crankshaft::android_auto {
class NavigationClusterChannel;
}  // namespace crankshaft::android_auto

// Boost.Asio types included via headers

class MediaPipeline;

/**
 * @brief Real Android Auto service implementation using AASDK
 *
 * Implements full Android Auto protocol using AASDK library.
 * Handles USB device detection, AOAP protocol, and media streaming.
 */
class RealAndroidAutoService : public AndroidAutoService {
  Q_OBJECT

 public:
  // Session state matches data-model.md Session entity states
  enum class SessionState {
    NEGOTIATING,  // Handshake in progress
    ACTIVE,       // Connection established and projecting
    SUSPENDED,    // Temporarily paused (network drop, user switch)
    ENDED,        // Cleanly disconnected
    ERROR         // Fatal error occurred
  };

  explicit RealAndroidAutoService(MediaPipeline* mediaPipeline, QObject* parent = nullptr);
  ~RealAndroidAutoService() override;

  void configureTransport(const QMap<QString, QVariant>& settings) override;
  void setWirelessNetworkManager(
      const std::shared_ptr<IWirelessNetworkManager>& manager) override;
  void setConnectionMode(const QString& mode) override;
  void requestVideoKeyframe(const QString& reason) override;
  void setVideoPaused(bool paused, const QString& reason) override;
  void setAudioOutputOnPhone(bool onPhone) override;
  bool sendRotaryInput(int steps) override;
  void setEventBus(EventBus* eventBus) {
    m_eventBus = eventBus;
  }

  bool initialise() override;
  void deinitialise() override;

  ConnectionState getConnectionState() const override {
    return m_state;
  }
  bool isConnected() const override {
    return m_state == ConnectionState::CONNECTED;
  }
  AndroidDevice getConnectedDevice() const override {
    return m_device;
  }

  bool startSearching() override;
  void stopSearching() override;
  bool connectToDevice(const QString& serial) override;
  bool disconnect() override;

  bool setDisplayResolution(const QSize& resolution) override;
  QSize getDisplayResolution() const override {
    return m_resolution;
  }

  bool setFramerate(int fps) override;
  int getFramerate() const override {
    return m_fps;
  }

  bool sendTouchInput(int x, int y, int action) override;
  bool sendKeyInput(int key_code, int action) override;

  bool requestAudioFocus() override;
  bool abandonAudioFocus() override;

  int getFrameDropCount() const override {
    return m_droppedFrames;
  }

  VideoTransportMode getVideoTransportMode() const override {
    return m_videoTransportMode;
  }
  void handleWebRtcSignalingMessage(const QString& topic, const QVariantMap& payload) override;
  int getLatency() const override {
    return m_latency;
  }

  bool setAudioEnabled(bool enabled) override;
  QJsonObject getAudioConfig() const override;

  // Channel configuration
  struct ChannelConfig {
    bool videoEnabled{true};
    bool mediaAudioEnabled{true};
    bool systemAudioEnabled{true};
    bool speechAudioEnabled{true};
    bool telephonyAudioEnabled{false};
    bool microphoneEnabled{true};
    bool inputEnabled{true};
    bool sensorEnabled{true};
    bool bluetoothEnabled{false};
  };

  struct DecodeControlConfig {
    bool enabled{true};
    bool dynamicTargetEnabled{true};
    int targetDepthNominalFrames{2};
    int targetDepthMinFrames{1};
    int targetDepthMaxFrames{4};
    int softCapFrames{3};
    int hardCapFrames{6};
    int hysteresisFloorFrames{2};
    bool admissionControlEnabled{true};
    int admissionThrottleStepPct{10};
    int admissionThrottleMaxPct{70};
    int queueSamplePeriodMs{33};
  };

  struct TelemetryConfig {
    bool enabled{true};
    bool localOnly{true};
    int retentionBudgetMb{100};
    int traceBufferMb{70};
    int metricsBufferMb{20};
    int emergencySnapshotMb{10};
    bool burstOnHardCapBreach{true};
    int burstDurationSeconds{10};
    int pretriggerRewindSeconds{2};
    int burstCooldownSeconds{30};
  };

  struct ThermalControlConfig {
    int level2TriggerTempC{75};
    int level2ClearTempC{72};
    bool emergencyDecodeThrottleEnabled{true};
  };

  void setChannelConfig(const ChannelConfig& config);
  ChannelConfig getChannelConfig() const {
    return m_channelConfig;
  }

 signals:
  /**
   * @brief Emitted when AA session state changes
   */
  void sessionStateChanged(const QString& sessionId, const QString& state);

 private:
  friend class AAControlEventHandler;
  friend class AAVideoEventHandler;
  friend class AAAudioEventHandler;
  friend class AAMicrophoneEventHandler;
  friend class AAInputEventHandler;
  friend class AASensorEventHandler;
  friend class AABluetoothEventHandler;
  friend class AAWifiProjectionEventHandler;
  friend class AAMediaStatusEventHandler;
  friend class AANavigationEventHandler;

  // Now playing / turn-by-turn from the phone (media playback status and
  // navigation status channels). Updated on the Qt thread only.
  void applyNowPlaying(const crankshaft::projection::NowPlaying& update, bool metadata, bool status);
  void applyNavigation(const std::function<void(crankshaft::projection::NavigationGuidance&)>& change);
  void resetProjectionInfo();
  void publishClusterText();
  void showClusterNavigation();
  void showClusterMedia();
  void loadClusterTextConfig();

  void setupAASDK();
  void cleanupAASDK();
  void setupChannels();
  void setupChannelsWithTransport();
  void cleanupChannels();
  void handleDeviceDetected();
  void handleDeviceRemoved();
  void handleConnectionEstablished();
  void handleConnectionLost();
  void updateStats();
  void transitionToState(ConnectionState newState);
  void startUSBHubDetection();
  [[nodiscard]] auto extractDeviceSerialFromUSB() -> QString;

  // Session state management
  void transitionToSessionState(SessionState newState);
  auto sessionStateToString(SessionState state) const -> QString;
  void createSessionForDevice(const QString& deviceId);
  void endCurrentSession();
  void updateSessionHeartbeat();

  // Channel event handlers
  void onVideoChannelUpdate(const QByteArray& data, int width, int height);
  void onMediaAudioChannelUpdate(const QByteArray& data);
  void onSystemAudioChannelUpdate(const QByteArray& data);
  void onSpeechAudioChannelUpdate(const QByteArray& data);
  void onSensorRequest();
  void onBluetoothPairingRequest(const QString& deviceName);
  void onChannelError(const QString& channelName, const QString& error);
  void resetProjectionStatus(const QString& reason);
  void publishProjectionStatus(const QString& reason);
  void setupWebRtcBridge();
  void teardownWebRtcBridge();
  void ensureProjectionIdleWatchdogTimer();
  void updateProjectionIdleWatchdog(const QString& reason);
  void stopProjectionIdleWatchdog(const QString& reason);
  void startControlPingLoop();
  void stopControlPingLoop();
  void sendControlPingRequest();
  [[nodiscard]] auto isProjectionReady() const -> bool;
  [[nodiscard]] auto isMediaAudioReady() const -> bool;
  void traceControlEvent(const QString& event, const QString& details = QString());
  void resetControlTrace(const QString& reason);
  void dumpControlTrace(const QString& reason) const;
  void traceServiceDiscoveryResponse() const;
  void traceChannelReceiveArm(const QString& channelName, const QString& reason);

  // Audio routing for AA channels
  void routeMediaAudioToVehicle(const QByteArray& audioData);
  void routeGuidanceAudioToVehicle(const QByteArray& audioData);
  void routeSystemAudioToVehicle(const QByteArray& audioData);

  // AASDK callbacks
  void onVideoFrame(const uint8_t* data, int size, int width, int height);
  void onAudioData(const QByteArray& data);
  void onUSBHotplug(bool connected);
  void checkForConnectedDevices();  // Fallback device detection
  void ensureAoapRetryResetTimer();
  void armAoapRetryResetWindowIfNeeded();
  void sendControlVersionRequest();
  void performImmediateTransportRecovery(const QString& reason);
  // Re-arms the receive callbacks on every active AASDK channel without
  // tearing down the transport. Called after a recoverable USB receive error
  // to keep the session alive rather than triggering a full disconnect/reconnect
  // cycle which would cause visible video pipeline disruption (flicker).
  void rearmActiveReceives();
  void scheduleVideoFocusKickAfterServiceDiscovery();
  void armNonControlReceivesAfterControlReady();
  void armDeferredChannelReceivesAfterServiceDiscovery();
  void armOptionalChannelReceivesAfterPrimaryStart();

  // Transport mode configuration
  enum class TransportMode { Auto, USB, Wireless };
  TransportMode getTransportMode() const;
  auto setupUSBTransport() -> bool;
  auto setupTCPTransport(const QString& host, quint16 port) -> bool;
  auto setupTCPServerTransport(quint16 port) -> bool;

  ConnectionState m_state{ConnectionState::DISCONNECTED};
  AndroidDevice m_device;
  QSize m_resolution{1024, 600};
  int m_fps{30};
  int m_videoDensity{160};
  int m_videoWidthMargin{0};
  int m_videoHeightMargin{0};
  bool m_audioEnabled{true};
  ChannelConfig m_channelConfig;
  // Channel config as configured, before the audio-on-phone override is applied.
  void applyAudioOnPhone(ChannelConfig& config) const;
  ChannelConfig m_requestedChannelConfig;
  bool m_hasRequestedChannelConfig{false};
  bool m_audioOnPhone{false};
  DecodeControlConfig m_decodeControlConfig;
  TelemetryConfig m_telemetryConfig;
  ThermalControlConfig m_thermalControlConfig;
  VideoTransportMode m_requestedVideoTransportMode{VideoTransportMode::WEBSOCKET_JPEG};
  VideoTransportMode m_videoTransportMode{VideoTransportMode::WEBSOCKET_JPEG};
  QString m_videoTransportFallbackReason;

  // Session state tracking
  SessionState m_sessionState{SessionState::ENDED};
  QString m_currentSessionId;
  QString m_currentDeviceId;

  // m_resolution: UI display size — used ONLY for touch coordinate scaling.
  //   Set by the UI via WebSocket "android-auto/display/resolution".
  //   Has NO effect on the phone's H.264 stream or GStreamer pipeline.
  // m_negotiatedVideoResolution: stream/decoder resolution — negotiated with
  //   the phone at service-discovery time and used for GStreamer decoder init.
  //   Set once from config via negotiatedVideoResolution() at session setup.
  QSize m_negotiatedVideoResolution{1920, 1080};
  SessionStore* m_sessionStore{nullptr};
  QTimer* m_heartbeatTimer{nullptr};
  EventBus* m_eventBus{nullptr};
  AudioRouter* m_audioRouter{nullptr};

  // Statistics
  int m_droppedFrames{0};
  int m_latency{0};
  quint64 m_videoChannelUpdateCount{0};
  quint64 m_videoPayloadCount{0};
  quint64 m_videoEncodedEmitCount{0};
  QElapsedTimer m_lastVideoEncodedEmitTimer;
  quint64 m_touchInputCount{0};

  quint64 m_videoDecodeSubmitCount{0};
  quint64 m_videoDecodeRejectCount{0};
  quint64 m_videoDecodedFrameCount{0};
  int m_videoDecodeBacklogEstimate{0};
  quint64 m_decodeHardCapBreachCount{0};
  quint64 m_decodeSoftCapHitCount{0};
  qint64 m_lastDecodeHardCapBreachMs{0};
  qint64 m_lastTelemetryBurstCaptureMs{0};
  quint64 m_mediaAudioUpdateCount{0};
  quint64 m_mediaAudioPayloadCount{0};
  quint64 m_mediaAudioMixCount{0};
  quint64 m_mediaAudioRouteFailures{0};
  quint64 m_systemAudioUpdateCount{0};
  quint64 m_speechAudioUpdateCount{0};
  quint64 m_sensorRequestCount{0};
  quint64 m_bluetoothPairingRequestCount{0};
  qint64 m_lastVideoChannelDebugMs{0};
  qint64 m_lastVideoDecodeDebugMs{0};
  qint64 m_lastMediaAudioDebugMs{0};
  qint64 m_lastSystemAudioDebugMs{0};
  qint64 m_lastSpeechAudioDebugMs{0};
  qint64 m_lastSensorDebugMs{0};
  qint64 m_lastBluetoothDebugMs{0};
  bool m_deviceGoneRecoveryScheduled{false};

  // Projection channel readiness tracking
  bool m_controlVersionReceived{false};
  bool m_serviceDiscoveryCompleted{false};
  bool m_videoChannelOpened{false};
  bool m_videoConfigured{false};
  bool m_videoStarted{false};
  qint64 m_lastKeyframeRequestMs{0};
  // Video paused by the UI (reversing camera on screen): native focus sent.
  bool m_videoPaused{false};
  // Keyframe requests in a row while the UI decoder stays stalled; used to
  // escalate from a focus kick to a focus toggle to a session reconnect.
  int m_keyframeRequestStreak{0};
  // When the session last entered CONNECTED (ms since epoch), 0 when not connected.
  qint64 m_connectedSinceMs{0};
  bool m_videoFrameReceived{false};
  bool m_mediaAudioConfigured{false};
  bool m_mediaAudioStarted{false};
  bool m_mediaAudioFrameReceived{false};
  bool m_nonControlReceivesArmed{false};
  bool m_optionalChannelsArmed{false};
  bool m_videoPayloadSeen{false};
  bool m_audioPayloadSeen{false};
  bool m_lastProjectionReady{false};
  bool m_aasdkTeardownInProgress{false};
  std::unique_ptr<GStreamerWebRtcBridge> m_webRtcBridge;
  QTimer* m_projectionIdleWatchdogTimer{nullptr};
  qint64 m_projectionIdleWatchdogStartedMs{0};
  int m_projectionIdleWatchdogTickCount{0};
  QString m_projectionIdleWatchdogLastReason;
  bool m_projectionIdleRecoveryScheduled{false};
  int m_projectionIdleRecoveryCount{0};
  int m_projectionStreamNudgeCount{0};
  qint64 m_projectionStreamLastNudgeMs{0};
  // Tracks non-control channel errors that happen before control/service
  // discovery completes so startup can tolerate transient races without
  // immediately tearing down the whole connection.
  int m_preHandshakeNonControlChannelErrorCount{0};
  qint64 m_preHandshakeNonControlChannelErrorWindowStartMs{0};
  // Epoch counter increments for each logical stream-nudge attempt
  int m_projectionStreamNudgeEpoch{0};
  // Last epoch that was counted towards the pre-start consecutive timeout counter
  int m_preStartNudgeLastCountedEpoch{0};
  int m_preStartNudgeNative2ConsecutiveTimeouts{0};
  int m_postDiscoveryNoDeviceGraceRecoveryCount{0};
  // Total number of times rearmActiveReceives() has fired; useful for
  // correlating log entries during USB disconnect/reconnect investigations.
  int m_rearmActiveReceivesCount{0};
  QTimer* m_controlPingTimer{nullptr};
  QSet<QString> m_channelReceiveArmTraceKeys;

  // AASDK components
  MediaPipeline* m_mediaPipeline{nullptr};
  // Use macro to allow switching between old and new aasdk
#ifdef CRANKSHAFT_AASDK_OLD_API
  std::unique_ptr<boost::asio::io_service> m_ioService;
#else
  std::shared_ptr<boost::asio::io_service> m_ioService;
#endif
  std::unique_ptr<QThread> m_aasdkThread;
  QTimer* m_ioServiceTimer{nullptr};
  QTimer* m_deviceDetectionTimer{nullptr};  // Fallback device detection timer
  QTimer* m_slowdownTimer{nullptr};         // Separate timer for slowdown logic

  // Transport configuration
  TransportMode m_transportMode{TransportMode::Auto};
  QString m_wirelessHost;
  quint16 m_wirelessPort{5277};
  bool m_wirelessEnabled{false};
  bool m_wirelessHotspotAutoStart{false};
  QString m_wirelessHotspotSsid;
  QString m_wirelessHotspotPassword;
  int m_wirelessHotspotChannel{0};
  QString m_wirelessHotspotBssid;
  // Address of this head unit on its own hotspot (what the phone connects to).
  // Kept separate from m_wirelessHost, which is the *phone's* address for
  // outbound "head unit server" connections.
  QString m_wirelessHotspotIp;
  std::shared_ptr<IWirelessNetworkManager> m_wirelessNetworkManager;

  // Native wireless Android Auto (Bluetooth RFCOMM bootstrap)
  bool m_wirelessBluetoothEnabled{true};
  int m_wirelessPairingWindowSeconds{120};
  QString m_wirelessBluetoothName;
  // Drop Bluetooth once wireless Android Auto runs, so calls stay on the phone.
  bool m_wirelessReleaseBluetooth{true};
  WirelessAABootstrap* m_wirelessBootstrap{nullptr};
  // Auto mode also listens for wireless phones next to the USB scan.
  bool m_wirelessListenInAutoMode{true};
  void startAutoModeWirelessListener();
  void startWirelessBootstrap();
  void stopWirelessTransport();
  auto currentWirelessInfo() -> aawireless::WifiInfo;

  // Strands for channel operations
  std::unique_ptr<boost::asio::io_service::strand> m_strand;

  // AOAP negotiation state
  bool m_aoapInProgress{false};
  int m_aoapAttempts{0};
  QTimer* m_aoapRetryResetTimer{nullptr};
  bool m_usbHubDetectionStarted{false};
  bool m_initialScanTriggered{false};
  quint64 m_usbSearchGeneration{0};
  int m_failedDeviceCheckCount{0};  // Track failed checks for slowdown (issue #83)
  static constexpr int m_aoapMaxAttempts = 3;
  static constexpr int m_aoapResetMs = 5 * 60 * 1000;  // 5 minutes

  // Pointers to AASDK objects (owned by io_service)
  std::shared_ptr<aasdk::usb::IUSBWrapper> m_usbWrapper;
  std::shared_ptr<aasdk::usb::IAccessoryModeQueryFactory> m_queryFactory;
  std::shared_ptr<aasdk::usb::IAccessoryModeQueryChainFactory> m_queryChainFactory;
  std::shared_ptr<aasdk::usb::IAccessoryModeQueryChain> m_activeAoapQueryChain;
  std::shared_ptr<aasdk::usb::IUSBHub> m_usbHub;
#ifdef CRANKSHAFT_AASDK_OLD_API
  aasdk::usb::IAOAPDevice::Pointer m_aoapDevice;
#else
  std::shared_ptr<aasdk::usb::IAOAPDevice> m_aoapDevice;
#endif
  std::shared_ptr<aasdk::transport::ITransport> m_transport;
  std::shared_ptr<aasdk::tcp::TCPWrapper> m_tcpWrapper;
  std::shared_ptr<boost::asio::ip::tcp::acceptor> m_tcpAcceptor;
  std::shared_ptr<boost::asio::ip::tcp::socket> m_tcpSocket;
  std::shared_ptr<aasdk::messenger::ICryptor> m_cryptor;
  std::shared_ptr<aasdk::messenger::IMessenger> m_messenger;

  // AASDK channels
  std::shared_ptr<aasdk::channel::mediasink::video::channel::VideoChannel> m_videoChannel;
  std::shared_ptr<aasdk::channel::mediasink::audio::channel::MediaAudioChannel> m_mediaAudioChannel;
  std::shared_ptr<aasdk::channel::mediasink::audio::channel::SystemAudioChannel>
      m_systemAudioChannel;
  std::shared_ptr<aasdk::channel::mediasink::audio::channel::GuidanceAudioChannel>
      m_speechAudioChannel;
  std::shared_ptr<aasdk::channel::mediasink::audio::channel::TelephonyAudioChannel>
      m_telephonyAudioChannel;
  std::shared_ptr<aasdk::channel::inputsource::InputSourceService> m_inputChannel;
  std::shared_ptr<aasdk::channel::sensorsource::SensorSourceService> m_sensorChannel;
  std::shared_ptr<aasdk::channel::bluetooth::BluetoothService> m_bluetoothChannel;
  std::shared_ptr<aasdk::channel::wifiprojection::IWifiProjectionService>
      m_wifiProjectionChannel;
  std::shared_ptr<aasdk::channel::mediasource::audio::MicrophoneAudioChannel> m_microphoneChannel;
  std::shared_ptr<aasdk::channel::mediaplaybackstatus::MediaPlaybackStatusService>
      m_mediaStatusChannel;
  std::shared_ptr<crankshaft::android_auto::NavigationClusterChannel> m_navigationChannel;
  std::shared_ptr<aasdk::channel::control::ControlServiceChannel> m_controlChannel;
  std::shared_ptr<AAControlEventHandler> m_controlEventHandler;
  int m_controlVersionRequestAttempts{0};
  int m_controlVersionRequestMaxAttempts{10};
  qint64 m_controlVersionFirstRequestMs{0};
  qint64 m_controlVersionLastRequestMs{0};
  int m_controlSendNative2ConsecutiveTimeouts{0};
  int m_controlTimeoutRecoveryCount{0};
  int m_sslStreamErrorCount{0};  // encrypted-stream failures recovered by reconnecting
  bool m_forceCleanupUsbResetOnce{false};
  bool m_controlHandshakeAwaitingActivation{false};
  qint64 m_controlHandshakeStartedMs{0};
  quint64 m_controlHandshakeEpoch{0};
  int m_controlHandshakeActivationRetryCount{0};
  QList<QString> m_controlTraceWindow;
  quint64 m_controlTraceSequence{0};
  qint64 m_controlTraceStartMs{0};
  int m_controlTraceWindowSize{40};
  std::shared_ptr<AAVideoEventHandler> m_videoEventHandler;
  std::shared_ptr<AAAudioEventHandler> m_mediaAudioEventHandler;
  std::shared_ptr<AAAudioEventHandler> m_systemAudioEventHandler;
  std::shared_ptr<AAAudioEventHandler> m_speechAudioEventHandler;
  std::shared_ptr<AAAudioEventHandler> m_telephonyAudioEventHandler;
  std::shared_ptr<AAInputEventHandler> m_inputEventHandler;
  std::shared_ptr<AASensorEventHandler> m_sensorEventHandler;
  std::shared_ptr<AAMicrophoneEventHandler> m_microphoneEventHandler;
  std::shared_ptr<AABluetoothEventHandler> m_bluetoothEventHandler;
  std::shared_ptr<AAWifiProjectionEventHandler> m_wifiProjectionEventHandler;
  std::shared_ptr<AAMediaStatusEventHandler> m_mediaStatusEventHandler;
  std::shared_ptr<AANavigationEventHandler> m_navigationEventHandler;

  crankshaft::projection::NowPlaying m_nowPlaying;
  crankshaft::projection::NavigationGuidance m_navigationGuidance;
  crankshaft::ibus::IkeGlyphs m_ikeGlyphs;
  QTimer* m_clusterScrollTimer{nullptr};
  int m_clusterScrollStep{0};
  int m_clusterAlertDistanceMeters{200};
  // Turn-by-turn shows on the cluster for a while after each new instruction
  // (and again when the turn gets close), then hands back to the media line.
  QTimer* m_clusterNavigationTimer{nullptr};
  bool m_clusterNavigationVisible{false};
  // Same idea for the song: shown after a track change or when playback
  // starts, then cleared.
  QTimer* m_clusterMediaTimer{nullptr};
  bool m_clusterMediaVisible{false};
  QString m_clusterSource;
  QVariantMap m_lastClusterText;

  // Multimedia components
  std::unique_ptr<IVideoDecoder> m_videoDecoder;
  std::unique_ptr<IAudioMixer> m_audioMixer;

  bool m_isInitialised{false};
  libusb_context* m_libusbContext{nullptr};
  // While a USB session is up, check once a second that the phone is still on
  // the bus. Unplugging (or leaving Android Auto on the phone) does not always
  // produce a channel error that tears the session down.
  QTimer* m_usbPresenceTimer{nullptr};
  int m_usbPresenceMisses{0};
  void checkUsbPhonePresent();
};
