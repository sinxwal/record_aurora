import 'dart:async';
import 'dart:io';

import 'package:flutter/material.dart';
import 'package:path_provider/path_provider.dart';
import 'package:record/record.dart';

void main() {
  runApp(const RecorderDemoApp());
}

class RecorderDemoApp extends StatelessWidget {
  const RecorderDemoApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      debugShowCheckedModeBanner: false,
      title: 'record_aurora example',
      theme: ThemeData(
        colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF0E7C86)),
        useMaterial3: true,
      ),
      home: const RecorderDemoPage(),
    );
  }
}

class RecorderDemoPage extends StatefulWidget {
  const RecorderDemoPage({super.key});

  @override
  State<RecorderDemoPage> createState() => _RecorderDemoPageState();
}

class _RecorderDemoPageState extends State<RecorderDemoPage> {
  static const List<AudioEncoder> _candidateEncoders = <AudioEncoder>[
    AudioEncoder.wav,
    AudioEncoder.aacLc,
    AudioEncoder.opus,
  ];

  final AudioRecorder _recorder = AudioRecorder();
  final List<String> _logs = <String>[];

  StreamSubscription<RecordState>? _stateSub;
  StreamSubscription<Amplitude>? _amplitudeSub;
  Timer? _durationTimer;

  RecordState _recordState = RecordState.stop;
  AudioEncoder _selectedEncoder = AudioEncoder.wav;
  List<AudioEncoder> _supportedEncoders = const <AudioEncoder>[];
  List<InputDevice> _devices = const <InputDevice>[];
  InputDevice? _selectedDevice;

  bool _hasPermission = false;
  bool _isLoading = true;
  bool _isBusy = false;

  double _currentDb = -160.0;
  double _maxDb = -160.0;
  Duration _recordDuration = Duration.zero;
  DateTime? _recordStartedAt;

  String? _lastPath;
  int? _lastSize;
  String? _lastSignature;
  String? _lastDetectedFormat;

  @override
  void initState() {
    super.initState();
    _stateSub = _recorder.onStateChanged().listen(_onStateChanged);
    _amplitudeSub = _recorder
        .onAmplitudeChanged(const Duration(milliseconds: 100))
        .listen(_onAmplitudeChanged);
    unawaited(_loadDiagnostics());
  }

  @override
  void dispose() {
    _durationTimer?.cancel();
    unawaited(_stateSub?.cancel());
    unawaited(_amplitudeSub?.cancel());
    _recorder.dispose();
    super.dispose();
  }

  Future<void> _loadDiagnostics() async {
    setState(() {
      _isLoading = true;
    });

    try {
      final hasPermission = await _recorder.hasPermission();
      final supported = <AudioEncoder>[];
      for (final encoder in _candidateEncoders) {
        if (await _recorder.isEncoderSupported(encoder)) {
          supported.add(encoder);
        }
      }

      final devices = await _recorder.listInputDevices();
      _log('permission=${hasPermission ? "granted" : "denied"}');
      _log('supported encoders: ${supported.map((e) => e.name).join(", ")}');
      _log('input devices: ${devices.length}');

      if (!mounted) {
        return;
      }

      setState(() {
        _hasPermission = hasPermission;
        _supportedEncoders = supported;
        if (supported.isNotEmpty && !supported.contains(_selectedEncoder)) {
          _selectedEncoder = supported.first;
        }
        _devices = devices;
        if (_selectedDevice != null &&
            !devices.any((device) => device.id == _selectedDevice!.id)) {
          _selectedDevice = null;
        }
      });
    } catch (error) {
      _log('diagnostics failed: $error');
    } finally {
      if (mounted) {
        setState(() {
          _isLoading = false;
        });
      }
    }
  }

  Future<void> _startRecording() async {
    if (_isBusy) {
      return;
    }

    setState(() {
      _isBusy = true;
    });

    try {
      final hasPermission = await _recorder.hasPermission();
      if (!hasPermission) {
        _log('microphone permission denied');
        if (mounted) {
          setState(() {
            _hasPermission = false;
          });
        }
        return;
      }

      final path = await _buildOutputPath(_selectedEncoder);
      final config = _buildConfig(_selectedEncoder, _selectedDevice);

      _log('start encoder=${_selectedEncoder.name} path=$path');
      await _recorder.start(config, path: path);

      if (!mounted) {
        return;
      }

      setState(() {
        _hasPermission = true;
        _recordStartedAt = DateTime.now();
        _recordDuration = Duration.zero;
        _lastPath = null;
        _lastSize = null;
        _lastSignature = null;
        _lastDetectedFormat = null;
      });
      _startDurationTimer();
    } catch (error) {
      _log('start failed: $error');
    } finally {
      if (mounted) {
        setState(() {
          _isBusy = false;
        });
      }
    }
  }

  Future<void> _stopRecording() async {
    if (_isBusy) {
      return;
    }

    setState(() {
      _isBusy = true;
      _recordState = RecordState.stop;
      _recordStartedAt = null;
    });

    _durationTimer?.cancel();

    try {
      final path = await _recorder.stop();
      _log('stop path=${path ?? "<null>"}');

      if (path == null) {
        if (mounted) {
          setState(() {
            _lastPath = null;
            _lastSize = null;
            _lastSignature = null;
            _lastDetectedFormat = null;
          });
        }
        return;
      }

      final details = await _readFileDetails(path);
      if (!mounted) {
        return;
      }

      setState(() {
        _lastPath = path;
        _lastSize = details.size;
        _lastSignature = details.signature;
        _lastDetectedFormat = details.detectedFormat;
        _recordStartedAt = null;
      });
      _log(
        'saved size=${details.size} signature=${details.signature} format=${details.detectedFormat}',
      );
    } catch (error) {
      _log('stop failed: $error');
    } finally {
      if (mounted) {
        setState(() {
          _isBusy = false;
        });
      }
    }
  }

  Future<void> _pauseRecording() async {
    try {
      if (mounted) {
        setState(() {
          _recordState = RecordState.pause;
        });
      }
      _durationTimer?.cancel();
      await _recorder.pause();
      _log('pause requested');
    } catch (error) {
      _log('pause failed: $error');
    }
  }

  Future<void> _resumeRecording() async {
    try {
      if (mounted) {
        setState(() {
          _recordState = RecordState.record;
          _recordStartedAt = DateTime.now().subtract(_recordDuration);
        });
      }
      _startDurationTimer();
      await _recorder.resume();
      _log('resume requested');
    } catch (error) {
      _log('resume failed: $error');
    }
  }

  Future<void> _deleteLastFile() async {
    final path = _lastPath;
    if (path == null) {
      return;
    }

    try {
      final file = File(path);
      if (await file.exists()) {
        await file.delete();
      }
      _log('deleted $path');
      if (!mounted) {
        return;
      }
      setState(() {
        _lastPath = null;
        _lastSize = null;
        _lastSignature = null;
        _lastDetectedFormat = null;
      });
    } catch (error) {
      _log('delete failed: $error');
    }
  }

  void _onStateChanged(RecordState state) {
    if (!mounted) {
      return;
    }

    setState(() {
      _recordState = state;
      if (state == RecordState.stop) {
        _recordStartedAt = null;
      }
    });

    _log('state=${state.name}');

    switch (state) {
      case RecordState.record:
        _startDurationTimer();
      case RecordState.pause:
        _durationTimer?.cancel();
      case RecordState.stop:
        _durationTimer?.cancel();
    }
  }

  void _onAmplitudeChanged(Amplitude amplitude) {
    if (!mounted) {
      return;
    }

    setState(() {
      _currentDb = amplitude.current;
      _maxDb = amplitude.max;
    });
  }

  void _startDurationTimer() {
    _durationTimer?.cancel();
    _durationTimer = Timer.periodic(const Duration(milliseconds: 100), (_) {
      final startedAt = _recordStartedAt;
      if (!mounted || startedAt == null || _recordState != RecordState.record) {
        return;
      }
      setState(() {
        _recordDuration = DateTime.now().difference(startedAt);
      });
    });
  }

  RecordConfig _buildConfig(AudioEncoder encoder, InputDevice? device) {
    switch (encoder) {
      case AudioEncoder.aacLc:
        return RecordConfig(
          encoder: encoder,
          bitRate: 64000,
          sampleRate: 48000,
          numChannels: 1,
          device: device,
        );
      case AudioEncoder.opus:
        return RecordConfig(
          encoder: encoder,
          bitRate: 128000,
          sampleRate: 48000,
          numChannels: 1,
          device: device,
        );
      case AudioEncoder.wav:
        return RecordConfig(
          encoder: encoder,
          sampleRate: 48000,
          numChannels: 1,
          device: device,
        );
      default:
        return RecordConfig(
          encoder: encoder,
          sampleRate: 48000,
          numChannels: 1,
          device: device,
        );
    }
  }

  Future<String> _buildOutputPath(AudioEncoder encoder) async {
    final directory = await getApplicationDocumentsDirectory();
    final extension = switch (encoder) {
      AudioEncoder.aacLc => 'aac',
      AudioEncoder.opus => 'ogg',
      AudioEncoder.wav => 'wav',
      _ => 'bin',
    };

    return '${directory.path}/audio_${DateTime.now().millisecondsSinceEpoch}.$extension';
  }

  Future<_RecordedFileDetails> _readFileDetails(String path) async {
    final file = File(path);
    final size = await file.length();
    final header =
        await file.openRead(0, 16).expand((chunk) => chunk).take(16).toList();
    final signature =
        header.map((byte) => byte.toRadixString(16).padLeft(2, '0')).join(' ');
    final detectedFormat = _detectFormat(header);
    return _RecordedFileDetails(
      size: size,
      signature: signature.isEmpty ? '<empty>' : signature,
      detectedFormat: detectedFormat,
    );
  }

  String _detectFormat(List<int> header) {
    if (header.length >= 4 &&
        header[0] == 0x52 &&
        header[1] == 0x49 &&
        header[2] == 0x46 &&
        header[3] == 0x46) {
      return 'WAV / RIFF';
    }
    if (header.length >= 4 &&
        header[0] == 0x4f &&
        header[1] == 0x67 &&
        header[2] == 0x67 &&
        header[3] == 0x53) {
      return 'Ogg / Opus';
    }
    if (header.length >= 2 &&
        header[0] == 0xff &&
        (header[1] == 0xf1 || header[1] == 0xf9)) {
      return 'AAC / ADTS';
    }
    return 'Unknown';
  }

  void _log(String message) {
    final line =
        '${DateTime.now().toIso8601String().substring(11, 19)} $message';
    _logs.insert(0, line);
    if (_logs.length > 20) {
      _logs.removeRange(20, _logs.length);
    }
    if (mounted) {
      setState(() {});
    }
  }

  double get _normalizedAmplitude {
    final normalized = (_currentDb + 60.0) / 60.0;
    return normalized.clamp(0.0, 1.0);
  }

  String _formatDuration(Duration duration) {
    final minutes = duration.inMinutes.remainder(60).toString().padLeft(2, '0');
    final seconds = duration.inSeconds.remainder(60).toString().padLeft(2, '0');
    final centiseconds = (duration.inMilliseconds.remainder(1000) ~/ 10)
        .toString()
        .padLeft(2, '0');
    return '$minutes:$seconds.$centiseconds';
  }

  bool get _canStart =>
      !_isBusy &&
      _recordState == RecordState.stop &&
      _supportedEncoders.contains(_selectedEncoder);

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(
        title: const Text('record_aurora example'),
        actions: <Widget>[
          IconButton(
            tooltip: 'Refresh diagnostics',
            onPressed: _isLoading ? null : _loadDiagnostics,
            icon: const Icon(Icons.refresh),
          ),
        ],
      ),
      body: SafeArea(
        child: _isLoading
            ? const Center(child: CircularProgressIndicator())
            : ListView(
                padding: const EdgeInsets.all(16),
                children: <Widget>[
                  _SectionCard(
                    title: 'Recorder',
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: <Widget>[
                        Wrap(
                          spacing: 12,
                          runSpacing: 12,
                          crossAxisAlignment: WrapCrossAlignment.center,
                          children: <Widget>[
                            SizedBox(
                              width: 220,
                              child: DropdownButtonFormField<AudioEncoder>(
                                key: ValueKey<String>(
                                  'encoder-${_selectedEncoder.name}-${_supportedEncoders.length}',
                                ),
                                initialValue: _selectedEncoder,
                                decoration: const InputDecoration(
                                  labelText: 'Encoder',
                                  border: OutlineInputBorder(),
                                ),
                                items: _supportedEncoders
                                    .map(
                                      (encoder) =>
                                          DropdownMenuItem<AudioEncoder>(
                                        value: encoder,
                                        child: Text(encoder.name),
                                      ),
                                    )
                                    .toList(),
                                onChanged: _recordState == RecordState.stop
                                    ? (value) {
                                        if (value != null) {
                                          setState(() {
                                            _selectedEncoder = value;
                                          });
                                        }
                                      }
                                    : null,
                              ),
                            ),
                            SizedBox(
                              width: 320,
                              child: DropdownButtonFormField<String>(
                                key: ValueKey<String>(
                                  'device-${_selectedDevice?.id ?? "default"}-${_devices.length}',
                                ),
                                initialValue: _selectedDevice?.id ?? '',
                                decoration: const InputDecoration(
                                  labelText: 'Input device',
                                  border: OutlineInputBorder(),
                                ),
                                items: <DropdownMenuItem<String>>[
                                  const DropdownMenuItem<String>(
                                    value: '',
                                    child: Text('Default device'),
                                  ),
                                  ..._devices.map(
                                    (device) => DropdownMenuItem<String>(
                                      value: device.id,
                                      child: Text(device.label),
                                    ),
                                  ),
                                ],
                                onChanged: _recordState == RecordState.stop
                                    ? (value) {
                                        setState(() {
                                          _selectedDevice =
                                              value == null || value.isEmpty
                                                  ? null
                                                  : _devices.firstWhere(
                                                      (device) =>
                                                          device.id == value,
                                                    );
                                        });
                                      }
                                    : null,
                              ),
                            ),
                          ],
                        ),
                        const SizedBox(height: 16),
                        Wrap(
                          spacing: 12,
                          runSpacing: 12,
                          children: <Widget>[
                            FilledButton.icon(
                              onPressed: _canStart ? _startRecording : null,
                              icon: const Icon(Icons.fiber_manual_record),
                              label: const Text('Start'),
                            ),
                            FilledButton.tonalIcon(
                              onPressed: _recordState == RecordState.record
                                  ? _pauseRecording
                                  : null,
                              icon: const Icon(Icons.pause),
                              label: const Text('Pause'),
                            ),
                            FilledButton.tonalIcon(
                              onPressed: _recordState == RecordState.pause
                                  ? _resumeRecording
                                  : null,
                              icon: const Icon(Icons.play_arrow),
                              label: const Text('Resume'),
                            ),
                            FilledButton.tonalIcon(
                              onPressed: _recordState != RecordState.stop
                                  ? _stopRecording
                                  : null,
                              icon: const Icon(Icons.stop),
                              label: const Text('Stop'),
                            ),
                            OutlinedButton.icon(
                              onPressed:
                                  _lastPath != null ? _deleteLastFile : null,
                              icon: const Icon(Icons.delete_outline),
                              label: const Text('Delete last file'),
                            ),
                          ],
                        ),
                        const SizedBox(height: 16),
                        Text(
                          'State: ${_recordState.name}',
                          style: theme.textTheme.titleMedium,
                        ),
                        const SizedBox(height: 4),
                        Text(
                          'Permission: ${_hasPermission ? "granted" : "denied"}',
                        ),
                        Text('Duration: ${_formatDuration(_recordDuration)}'),
                        const SizedBox(height: 12),
                        ClipRRect(
                          borderRadius: BorderRadius.circular(6),
                          child: LinearProgressIndicator(
                            minHeight: 18,
                            value: _normalizedAmplitude,
                          ),
                        ),
                        const SizedBox(height: 8),
                        Text(
                          'Amplitude current=${_currentDb.toStringAsFixed(1)} dB, max=${_maxDb.toStringAsFixed(1)} dB',
                        ),
                      ],
                    ),
                  ),
                  const SizedBox(height: 16),
                  _SectionCard(
                    title: 'Last File',
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: <Widget>[
                        _InfoRow(label: 'Path', value: _lastPath ?? '<none>'),
                        _InfoRow(
                          label: 'Size',
                          value: _lastSize?.toString() ?? '<none>',
                        ),
                        _InfoRow(
                          label: 'Detected',
                          value: _lastDetectedFormat ?? '<none>',
                        ),
                        _InfoRow(
                          label: 'Signature',
                          value: _lastSignature ?? '<none>',
                        ),
                      ],
                    ),
                  ),
                  const SizedBox(height: 16),
                  _SectionCard(
                    title: 'Devices',
                    child: _devices.isEmpty
                        ? const Text('No input devices reported.')
                        : Column(
                            crossAxisAlignment: CrossAxisAlignment.start,
                            children: _devices
                                .map(
                                  (device) =>
                                      Text('${device.id}  |  ${device.label}'),
                                )
                                .toList(),
                          ),
                  ),
                  const SizedBox(height: 16),
                  _SectionCard(
                    title: 'Log',
                    child: _logs.isEmpty
                        ? const Text('No events yet.')
                        : Column(
                            crossAxisAlignment: CrossAxisAlignment.start,
                            children: _logs.map((line) => Text(line)).toList(),
                          ),
                  ),
                ],
              ),
      ),
    );
  }
}

class _RecordedFileDetails {
  const _RecordedFileDetails({
    required this.size,
    required this.signature,
    required this.detectedFormat,
  });

  final int size;
  final String signature;
  final String detectedFormat;
}

class _SectionCard extends StatelessWidget {
  const _SectionCard({required this.title, required this.child});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Card(
      elevation: 0,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(8),
        side: BorderSide(color: Theme.of(context).colorScheme.outlineVariant),
      ),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: <Widget>[
            Text(title, style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 12),
            child,
          ],
        ),
      ),
    );
  }
}

class _InfoRow extends StatelessWidget {
  const _InfoRow({required this.label, required this.value});

  final String label;
  final String value;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 8),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: <Widget>[
          Text(label, style: Theme.of(context).textTheme.labelMedium),
          const SizedBox(height: 2),
          SelectableText(value),
        ],
      ),
    );
  }
}
