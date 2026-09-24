using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace PadsWorshipPlayer;

public partial class PadChannelControl : UserControl
{
    public event Action<int>? FamilyChanged;
    public event Action<bool>? PlaybackToggled;
    public event Action<double>? VolumeChanged;
    public double Volume => VolumeFader.Value;

    public PadChannelControl(int channelNumber)
    {
        InitializeComponent();
        VolumeFader.ValueChanged += VolumeFader_OnValueChanged;
        ChannelTitle.Text = $"CAMADA {channelNumber:00}";
        UpdateVolumeText();
    }

    public void SetFamilies(IEnumerable<string> names, int selectedIndex)
    {
        FamilySelector.ItemsSource = names.ToArray();
        FamilySelector.SelectedIndex = selectedIndex;
    }

    public void SetVolume(double value) => VolumeFader.Value = Math.Clamp(value, 0, 1);

    public void SetPlaying(bool isPlaying)
    {
        PlaybackButton.IsEnabled = true;
        PlaybackButton.Content = isPlaying ? "PARAR" : "TOCAR";
        PlaybackButton.Background = isPlaying
            ? new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(103, 45, 81))
            : new System.Windows.Media.SolidColorBrush(System.Windows.Media.Color.FromRgb(56, 39, 93));
    }

    public void SetLoading()
    {
        PlaybackButton.Content = "ABRINDO...";
        PlaybackButton.IsEnabled = false;
    }

    private void FamilySelector_OnSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (FamilySelector.SelectedIndex >= 0)
            FamilyChanged?.Invoke(FamilySelector.SelectedIndex);
    }

    private void PlaybackButton_OnClick(object sender, RoutedEventArgs e) =>
        PlaybackToggled?.Invoke(PlaybackButton.Content?.ToString() != "PARAR");

    private void VolumeFader_OnValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        UpdateVolumeText();
        VolumeChanged?.Invoke(VolumeFader.Value);
    }

    private void VolumeFader_OnPreviewMouseWheel(object sender, MouseWheelEventArgs e)
    {
        VolumeFader.Value = Math.Clamp(VolumeFader.Value + e.Delta / 120d * 0.05, 0, 1);
        e.Handled = true;
    }

    private void UpdateVolumeText() => VolumeText.Text = $"{VolumeFader.Value:P0}";
}
