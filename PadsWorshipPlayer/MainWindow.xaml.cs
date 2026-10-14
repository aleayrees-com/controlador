using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Threading;

namespace PadsWorshipPlayer;

public partial class MainWindow : Window
{
    private readonly PadLibrary _library;
    private readonly ChannelState[] _channels;
    private AudioOutputChoice[] _outputs;
    private readonly DispatcherTimer _settingsTimer = new() { Interval = TimeSpan.FromMilliseconds(500) };
    private AudioEngineHost? _audioEngine;
    private Task _lastAudioClose = Task.CompletedTask;
    private Task<AudioEngineHost>? _openingEngine;
    private int _openingOutputIndex = -1;
    private bool _openingTimedOut;
    private bool _updatingOutputs;
    private int _outputGeneration;
    private int _playRequestGeneration;
    private int _toneIndex;
    private int _outputIndex;
    private int _toneChangeVersion;
    private double _transitionSeconds = 3;

    public MainWindow()
    {
        InitializeComponent();
        _settingsTimer.Tick += SettingsTimer_OnTick;
        var savedSettings = LoadSettings();
        _library = PadLibrary.Scan(FindPadDirectory());
        _outputs = AudioOutputChoice.Discover();
        _toneIndex = Math.Clamp(savedSettings.ToneIndex, 0, PadLibrary.AllTones.Length - 1);
        _transitionSeconds = double.IsFinite(savedSettings.TransitionSeconds)
            ? Math.Clamp(savedSettings.TransitionSeconds, 1, 10) : 3;
        TransitionSlider.Value = _transitionSeconds;
        TransitionText.Text = $"TRANSIÇÃO · {_transitionSeconds:0} s";
        _outputIndex = FindOutputIndex(savedSettings.OutputId);
        ToneSelector.ItemsSource = PadLibrary.AllTones.Select(tone => tone.Label).ToArray();
        OutputSelector.ItemsSource = _outputs.Select(output => output.Label).ToArray();
        ToneSelector.SelectedIndex = _toneIndex;
        OutputSelector.SelectedIndex = _outputIndex;
        _channels = CreateChannels(savedSettings.Channels ?? []);
        ShowLibraryStatus();
    }

    private ChannelState[] CreateChannels(SavedChannel[] savedChannels)
    {
        var states = new ChannelState[4];
        for (var index = 0; index < states.Length; index++)
            states[index] = CreateChannel(index, savedChannels.ElementAtOrDefault(index));
        return states;
    }

    private ChannelState CreateChannel(int index, SavedChannel? saved)
    {
        var channelIndex = index;
        var control = new PadChannelControl(channelIndex + 1);
        var familyIndex = FindFamilyIndex(saved?.FamilyName, channelIndex);
        var savedVolume = saved?.Volume ?? 0.75;
        var volume = double.IsFinite(savedVolume) ? Math.Clamp(savedVolume, 0, 1) : 0.75;
        control.SetFamilies(_library.Families.Select(family => family.Name), familyIndex);
        control.SetVolume(volume);
        ChannelGrid.Children.Add(control);
        control.FamilyChanged += selected => _ = ChangeFamilyAsync(channelIndex, selected);
        control.PlaybackToggled += shouldPlay => _ = TogglePlaybackAsync(channelIndex, shouldPlay);
        control.VolumeChanged += newVolume => SetVolume(channelIndex, newVolume);
        return new ChannelState(control, familyIndex, volume);
    }

    private int FindFamilyIndex(string? savedName, int channelIndex)
    {
        if (!string.IsNullOrWhiteSpace(savedName))
            for (var index = 0; index < _library.Families.Length; index++)
                if (string.Equals(_library.Families[index].Name, savedName, StringComparison.OrdinalIgnoreCase))
                    return index;
        return _library.Families.Length == 0 ? -1 : channelIndex % _library.Families.Length;
    }

    private int FindOutputIndex(string? savedId)
    {
        var index = Array.FindIndex(_outputs, output => output.Id == savedId);
        return index >= 0 ? index : 0;
    }

    private async Task ChangeFamilyAsync(int channelIndex, int familyIndex)
    {
        var channel = _channels[channelIndex];
        channel.FamilyIndex = familyIndex;
        await ReloadChannelAsync(channelIndex);
        ScheduleSettingsSave();
    }

    private async Task TogglePlaybackAsync(int channelIndex, bool shouldPlay)
    {
        var channel = _channels[channelIndex];
        var channelVersion = ++channel.PlaybackRequestVersion;
        if (!shouldPlay)
        {
            channel.IsPlaying = false;
            channel.Control.SetPlaying(false);
            _audioEngine?.FadeOut(channelIndex);
            return;
        }
        var requestGeneration = _playRequestGeneration;
        var openingEngine = _audioEngine is null;
        var chosenOutput = _outputs[_outputIndex];
        channel.Control.SetLoading();
        StatusText.Text = $"Abrindo {_outputs[_outputIndex].Label}...";
        try
        {
            var engine = await EnsureAudioEngineAsync();
            if (openingEngine && engine.InitialPath(channelIndex) != ResolveToneFile(channel))
                await engine.TransitionToAsync(channelIndex, ResolveToneFile(channel), _transitionSeconds);
            await channel.PendingTransition;
            if (requestGeneration != _playRequestGeneration ||
                channelVersion != channel.PlaybackRequestVersion)
            {
                channel.Control.SetPlaying(false);
                return;
            }
            engine.Start(channelIndex);
            channel.IsPlaying = true;
            channel.Control.SetPlaying(true);
            ShowLibraryStatus();
        }
        catch (Exception error)
        {
            if (channelVersion != channel.PlaybackRequestVersion)
                return;
            channel.IsPlaying = false;
            channel.Control.SetPlaying(false);
            if (requestGeneration == _playRequestGeneration)
                StatusText.Text = $"Não foi possível tocar em {chosenOutput.Label}: {error.Message}";
        }
    }

    private async Task<AudioEngineHost> EnsureAudioEngineAsync()
    {
        if (_audioEngine is not null)
            return _audioEngine;
        await Task.WhenAny(_lastAudioClose, Task.Delay(200));
        if (_openingEngine is null || _openingOutputIndex != _outputIndex)
            BeginAudioOpen();
        if (_openingTimedOut)
            throw new TimeoutException("Esta saída ainda não respondeu; escolha outra saída de áudio.");
        return await AwaitAudioOpenAsync(_openingEngine!, _outputGeneration);
    }

    private async Task<AudioEngineHost> AwaitAudioOpenAsync(Task<AudioEngineHost> task, int generation)
    {
        if (await Task.WhenAny(task, Task.Delay(TimeSpan.FromSeconds(5))) != task)
        {
            if (ReferenceEquals(_openingEngine, task))
                _openingTimedOut = true;
            _ = DisposeLateAudioOpenAsync(task);
            throw new TimeoutException("A placa não respondeu em 5 segundos; escolha outra saída de áudio.");
        }
        return await CompleteAudioOpenAsync(task, generation);
    }

    private async Task<AudioEngineHost> CompleteAudioOpenAsync(Task<AudioEngineHost> task, int generation)
    {
        AudioEngineHost engine;
        try
        {
            engine = await task;
        }
        catch
        {
            if (ReferenceEquals(_openingEngine, task))
                _openingEngine = null;
            throw;
        }
        if (generation != _outputGeneration)
        {
            engine.Dispose();
            throw new OperationCanceledException("A saída mudou durante a abertura do áudio.");
        }
        if (ReferenceEquals(_openingEngine, task))
            _openingEngine = null;
        AttachAudioEngine(engine);
        return engine;
    }

    private void AttachAudioEngine(AudioEngineHost engine)
    {
        engine.Faulted += OnAudioFault;
        if (engine.FaultMessage is not null)
        {
            engine.Dispose();
            throw new InvalidOperationException($"A saída parou durante a abertura: {engine.FaultMessage}");
        }
        _audioEngine = engine;
    }

    private void BeginAudioOpen()
    {
        var choice = _outputs[_outputIndex];
        var requests = _channels.Select(channel =>
            new ChannelAudioRequest(ResolveToneFile(channel), channel.UserVolume)).ToArray();
        _openingEngine = AudioEngineHost.OpenAsync(choice, requests);
        _openingOutputIndex = _outputIndex;
        _openingTimedOut = false;
    }

    private async Task DisposeLateAudioOpenAsync(Task<AudioEngineHost> task)
    {
        try
        {
            var engine = await task;
            engine.Dispose();
        }
        catch (Exception)
        {
            // O erro da abertura já foi mostrado ao usuário pelo timeout.
        }
        if (ReferenceEquals(_openingEngine, task))
            _openingEngine = null;
    }

    private async Task ReloadChannelAsync(int channelIndex)
    {
        if (_audioEngine is null)
            return;
        var channel = _channels[channelIndex];
        try
        {
            channel.PendingTransition = _audioEngine.TransitionToAsync(
                channelIndex, ResolveToneFile(channel), _transitionSeconds);
            await channel.PendingTransition;
        }
        catch (Exception error)
        {
            StatusText.Text = $"Falha ao mudar pad ou tom: {error.Message}";
        }
    }

    private string? ResolveToneFile(ChannelState channel)
    {
        var family = _library.Families.ElementAtOrDefault(channel.FamilyIndex);
        return family is null ? null : _library.FindFile(family, _toneIndex);
    }

    private void StopAllButton_OnClick(object sender, RoutedEventArgs e)
    {
        _playRequestGeneration++;
        for (var index = 0; index < _channels.Length; index++)
        {
            _channels[index].PlaybackRequestVersion++;
            _channels[index].IsPlaying = false;
            _channels[index].Control.SetPlaying(false);
            _audioEngine?.FadeOut(index);
        }
    }

    private void SetVolume(int channelIndex, double volume)
    {
        _channels[channelIndex].UserVolume = volume;
        _audioEngine?.SetVolume(channelIndex, volume);
        ScheduleSettingsSave();
    }

    private async void ToneSelector_OnSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_channels is null || ToneSelector.SelectedIndex < 0)
            return;
        _toneIndex = ToneSelector.SelectedIndex;
        var changeVersion = ++_toneChangeVersion;
        await Task.WhenAll(Enumerable.Range(0, _channels.Length).Select(ReloadChannelAsync));
        if (changeVersion != _toneChangeVersion)
            return;
        StatusText.Text = $"Tom global: {PadLibrary.AllTones[_toneIndex].Label}";
        ScheduleSettingsSave();
    }

    private void TransitionSlider_OnValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_channels is null)
            return;
        _transitionSeconds = TransitionSlider.Value;
        TransitionText.Text = $"TRANSIÇÃO · {_transitionSeconds:0} s";
        ScheduleSettingsSave();
    }

    private void OutputSelector_OnSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_channels is null || _updatingOutputs || OutputSelector.SelectedIndex < 0)
            return;
        _outputGeneration++;
        _playRequestGeneration++;
        ReleaseAudioEngine();
        StopChannelButtons();
        _outputIndex = OutputSelector.SelectedIndex;
        StatusText.Text = $"Saída selecionada: {_outputs[_outputIndex].Label}";
        ScheduleSettingsSave();
    }

    private async void OutputSelector_OnDropDownOpened(object sender, EventArgs e)
    {
        try
        {
            var discovered = await Task.Run(AudioOutputChoice.Discover);
            if (!IsLoaded)
                return;
            var selectedId = _outputs[_outputIndex].Id;
            _updatingOutputs = true;
            _outputs = discovered;
            _outputIndex = FindOutputIndex(selectedId);
            OutputSelector.ItemsSource = discovered.Select(output => output.Label).ToArray();
            OutputSelector.SelectedIndex = _outputIndex;
            if (_outputs[_outputIndex].Id != selectedId)
            {
                _outputGeneration++;
                _playRequestGeneration++;
                ReleaseAudioEngine();
                StopChannelButtons();
                StatusText.Text = "A saída anterior foi desconectada; selecione uma saída disponível.";
                ScheduleSettingsSave();
            }
        }
        catch (Exception error)
        {
            StatusText.Text = $"Não foi possível atualizar as saídas: {error.Message}";
        }
        finally
        {
            _updatingOutputs = false;
        }
    }

    private void OnAudioFault(string reason)
    {
        Dispatcher.BeginInvoke(() =>
        {
            _playRequestGeneration++;
            StopChannelButtons();
            ReleaseAudioEngine();
            StatusText.Text = $"Falha na saída de áudio: {reason}";
        });
    }

    private void StopChannelButtons()
    {
        foreach (var channel in _channels)
        {
            channel.IsPlaying = false;
            channel.Control.SetPlaying(false);
        }
    }

    private void ReleaseAudioEngine()
    {
        var engine = _audioEngine;
        _audioEngine = null;
        if (engine is null)
            return;
        engine.Dispose();
        _lastAudioClose = engine.WhenClosed;
    }

    private static string FindPadDirectory()
    {
        var directory = new DirectoryInfo(AppContext.BaseDirectory);
        for (var depth = 0; directory is not null && depth < 6; depth++, directory = directory.Parent)
        {
            var candidate = Path.Combine(directory.FullName, "Pads");
            if (Directory.Exists(candidate))
                return candidate;
        }
        return string.Empty;
    }

    private static UserSettings LoadSettings()
    {
        try
        {
            var path = GetSettingsPath();
            return File.Exists(path)
                ? JsonSerializer.Deserialize<UserSettings>(File.ReadAllText(path)) ?? UserSettings.Default
                : UserSettings.Default;
        }
        catch (Exception error) when (error is IOException or JsonException or UnauthorizedAccessException)
        {
            return UserSettings.Default;
        }
    }

    private void ScheduleSettingsSave()
    {
        _settingsTimer.Stop();
        _settingsTimer.Start();
    }

    private void SettingsTimer_OnTick(object? sender, EventArgs e)
    {
        _settingsTimer.Stop();
        SaveSettings();
    }

    private void SaveSettings()
    {
        var channels = _channels.Select(channel =>
        {
            var familyName = _library.Families.ElementAtOrDefault(channel.FamilyIndex)?.Name ?? string.Empty;
            return new SavedChannel(familyName, channel.UserVolume);
        }).ToArray();
        var settings = new UserSettings(_toneIndex, channels, _outputs[_outputIndex].Id, _transitionSeconds);
        var path = GetSettingsPath();
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, JsonSerializer.Serialize(settings));
    }

    private static string GetSettingsPath() => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "PadsWorshipPlayer", "settings.json");

    private void ShowLibraryStatus()
    {
        StatusText.Text = _library.Families.Length == 0
            ? "Não encontrei a biblioteca Pads ao lado do aplicativo."
            : $"{_library.Families.Length} tipos carregados · início 10 s, loop do segundo 10 até o fim";
    }

    protected override void OnClosed(EventArgs e)
    {
        _settingsTimer.Stop();
        _outputGeneration++;
        _playRequestGeneration++;
        SaveSettings();
        ReleaseAudioEngine();
        base.OnClosed(e);
    }

    private sealed class ChannelState(PadChannelControl control, int familyIndex, double volume)
    {
        public PadChannelControl Control { get; } = control;
        public int FamilyIndex { get; set; } = familyIndex;
        public double UserVolume { get; set; } = volume;
        public bool IsPlaying { get; set; }
        public int PlaybackRequestVersion { get; set; }
        public Task PendingTransition { get; set; } = Task.CompletedTask;
    }

    private sealed record SavedChannel(string FamilyName, double Volume);
    private sealed record UserSettings(int ToneIndex, SavedChannel[] Channels, string? OutputId, double TransitionSeconds = 3)
    {
        public static UserSettings Default { get; } = new(0, [], AudioOutputChoice.DefaultId, 3);
    }
}
