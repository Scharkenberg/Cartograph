// The look of the app. Read at run time, so the app needs no XAML compiler. Only what build 10240 knows may be used here.
// The colors are those of the map; magenta, which aeronautical charts use for courses, is the one color no map feature has.
#pragma once

constexpr wchar_t ChromeXaml[] = LR"(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
<Grid.Resources><ResourceDictionary>
  <ResourceDictionary.ThemeDictionaries>
    <ResourceDictionary x:Key="Dark">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#E00B0D10"/><GradientStop Offset="0.6" Color="#900B0D10"/><GradientStop Offset="1" Color="#000B0D10"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#0B0D10"/><SolidColorBrush x:Key="Surface" Color="#171B21"/>
      <SolidColorBrush x:Key="Raised" Color="#222830"/><SolidColorBrush x:Key="Line" Color="#313943"/>
      <SolidColorBrush x:Key="Ink" Color="#E8EAED"/><SolidColorBrush x:Key="Soft" Color="#A3A9B1"/>
      <SolidColorBrush x:Key="Accent" Color="#FF5C9E"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="Light">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#E0F6F5F2"/><GradientStop Offset="0.6" Color="#90F6F5F2"/><GradientStop Offset="1" Color="#00F6F5F2"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#F6F5F2"/><SolidColorBrush x:Key="Surface" Color="#FFFFFF"/>
      <SolidColorBrush x:Key="Raised" Color="#F1EFEA"/><SolidColorBrush x:Key="Line" Color="#D3CFC7"/>
      <SolidColorBrush x:Key="Ink" Color="#23272C"/><SolidColorBrush x:Key="Soft" Color="#5F666E"/>
      <SolidColorBrush x:Key="Accent" Color="#C8186A"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="HighContrast">
      <SolidColorBrush x:Key="Shade" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Ground" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Surface" Color="{ThemeResource SystemColorWindowColor}"/>
      <SolidColorBrush x:Key="Raised" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Line" Color="{ThemeResource SystemColorWindowTextColor}"/>
      <SolidColorBrush x:Key="Ink" Color="{ThemeResource SystemColorWindowTextColor}"/><SolidColorBrush x:Key="Soft" Color="{ThemeResource SystemColorWindowTextColor}"/>
      <SolidColorBrush x:Key="Accent" Color="{ThemeResource SystemColorHighlightColor}"/>
    </ResourceDictionary>
  </ResourceDictionary.ThemeDictionaries>

  <Style x:Key="Flat" TargetType="Button">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="Background" Value="Transparent"/>
    <Setter Property="Padding" Value="0"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/>
    <Setter Property="HorizontalAlignment" Value="Stretch"/><Setter Property="HorizontalContentAlignment" Value="Stretch"/>
    <Setter Property="VerticalContentAlignment" Value="Center"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/>
          <VisualState x:Name="PointerOver"><VisualState.Setters><Setter Target="Hot.Opacity" Value="0.07"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Hot.Opacity" Value="0.16"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Disabled"/>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border Background="{TemplateBinding Background}" BorderBrush="{TemplateBinding BorderBrush}" BorderThickness="{TemplateBinding BorderThickness}" CornerRadius="10"/>
        <Border x:Name="Hot" Background="{ThemeResource Ink}" Opacity="0" CornerRadius="10"/>
        <ContentPresenter Content="{TemplateBinding Content}" ContentTemplate="{TemplateBinding ContentTemplate}" Foreground="{TemplateBinding Foreground}" Padding="{TemplateBinding Padding}"
          HorizontalContentAlignment="{TemplateBinding HorizontalContentAlignment}" VerticalContentAlignment="{TemplateBinding VerticalContentAlignment}"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
  <Style x:Key="Choice" TargetType="RadioButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="Padding" Value="0"/>
    <Setter Property="HorizontalAlignment" Value="Stretch"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="RadioButton">
      <StackPanel Background="Transparent">
        <VisualStateManager.VisualStateGroups>
          <VisualStateGroup x:Name="CommonStates"><VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"/>
            <VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Picture.Opacity" Value="0.7"/></VisualState.Setters></VisualState>
            <VisualState x:Name="Disabled"/></VisualStateGroup>
          <VisualStateGroup x:Name="CheckStates"><VisualState x:Name="Unchecked"/><VisualState x:Name="Indeterminate"/>
            <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Mark.Opacity" Value="1"/></VisualState.Setters></VisualState></VisualStateGroup>
        </VisualStateManager.VisualStateGroups>
        <Viewbox x:Name="Picture"><Grid Width="96" Height="60">
          <ContentPresenter Content="{TemplateBinding Content}"/>
          <Border BorderBrush="{ThemeResource Line}" BorderThickness="1" CornerRadius="9"/>
          <Border x:Name="Mark" BorderBrush="{ThemeResource Accent}" BorderThickness="2.5" CornerRadius="9" Opacity="0"/>
        </Grid></Viewbox>
        <TextBlock Text="{Binding Tag, RelativeSource={RelativeSource TemplatedParent}}" FontSize="13" Margin="0,6,0,0" HorizontalAlignment="Center"/>
      </StackPanel>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
)" LR"(
  <Style x:Key="Action" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Background" Value="{ThemeResource Raised}"/><Setter Property="Height" Value="40"/><Setter Property="Padding" Value="14,0"/>
    <Setter Property="Margin" Value="0,0,8,0"/><Setter Property="FontSize" Value="14"/><Setter Property="HorizontalAlignment" Value="Left"/>
  </Style>
  <Style x:Key="Input" TargetType="TextBox">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="FontSize" Value="15"/><Setter Property="Height" Value="40"/><Setter Property="Padding" Value="12,9"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="TextBox">
      <Grid>
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"/><VisualState x:Name="Disabled"/>
          <VisualState x:Name="Focused"><VisualState.Setters><Setter Target="Mark.Opacity" Value="1"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border Background="{ThemeResource Raised}" CornerRadius="10"/>
        <Border x:Name="Mark" BorderBrush="{ThemeResource Accent}" BorderThickness="2" CornerRadius="10" Opacity="0"/>
        <ScrollViewer x:Name="ContentElement" Padding="{TemplateBinding Padding}" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Hidden" ZoomMode="Disabled" IsTabStop="False"/>
        <ContentPresenter x:Name="PlaceholderTextContentPresenter" Content="{TemplateBinding PlaceholderText}" Foreground="{ThemeResource Soft}" Padding="{TemplateBinding Padding}" IsHitTestVisible="False"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
  <Style x:Key="Chip" TargetType="ToggleButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/>
    <Setter Property="Height" Value="40"/><Setter Property="Padding" Value="14,0"/><Setter Property="Margin" Value="0,0,8,0"/><Setter Property="FontSize" Value="14"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ToggleButton">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"/><VisualState x:Name="Disabled"/><VisualState x:Name="Indeterminate"/>
          <VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.6"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Mark.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPointerOver"><VisualState.Setters><Setter Target="Mark.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPressed"><VisualState.Setters><Setter Target="Mark.Opacity" Value="0.6"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border x:Name="Back" Background="{ThemeResource Raised}" CornerRadius="10"/>
        <Border x:Name="Mark" BorderBrush="{ThemeResource Accent}" BorderThickness="2" CornerRadius="10" Opacity="0"/>
        <ContentPresenter Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}" Padding="{TemplateBinding Padding}" HorizontalContentAlignment="Center" VerticalContentAlignment="Center"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
  <Style x:Key="Heading" TargetType="TextBlock">
    <Setter Property="FontSize" Value="13"/><Setter Property="FontWeight" Value="SemiBold"/><Setter Property="Foreground" Value="{ThemeResource Soft}"/>
    <Setter Property="VerticalAlignment" Value="Center"/>
  </Style>
  <DataTemplate x:Key="Place"><StackPanel Orientation="Horizontal">
    <Path VerticalAlignment="Center" Margin="0,0,10,0" Fill="{ThemeResource Accent}" Data="M7,0 C11,0 14,3 14,7 C14,11.5 9,15 7,18 C5,15 0,11.5 0,7 C0,3 3,0 7,0 Z M7,4.6 A2.4,2.4 0 1 0 7,9.4 A2.4,2.4 0 1 0 7,4.6 Z"/>
    <TextBlock Text="{Binding}" FontSize="14" VerticalAlignment="Center" MaxWidth="180" TextTrimming="CharacterEllipsis"/>
  </StackPanel></DataTemplate>
  <Style x:Key="PlaceButton" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Background" Value="{ThemeResource Raised}"/><Setter Property="ContentTemplate" Value="{StaticResource Place}"/>
    <Setter Property="Height" Value="44"/><Setter Property="Padding" Value="12,0,14,0"/><Setter Property="Margin" Value="0,0,8,0"/>
  </Style>
</ResourceDictionary></Grid.Resources>
)" LR"(
<Grid Background="{ThemeResource Ground}">
  <Grid x:Name="MapHost"/>
  <Border x:Name="Shade" VerticalAlignment="Top" IsHitTestVisible="False" Background="{ThemeResource Shade}"/>

  <Border x:Name="Stats" Visibility="Collapsed" IsHitTestVisible="False" HorizontalAlignment="Left" VerticalAlignment="Top" Background="{ThemeResource Surface}"
    BorderBrush="{ThemeResource Line}" BorderThickness="1" CornerRadius="10" Padding="10,7" Opacity="0.92">
    <TextBlock x:Name="StatsText" FontSize="11" Foreground="{ThemeResource Ink}"/>
  </Border>

  <StackPanel x:Name="Tools" HorizontalAlignment="Right" VerticalAlignment="Top">
    <StackPanel.Transitions><TransitionCollection><EntranceThemeTransition FromHorizontalOffset="40" FromVerticalOffset="0"/></TransitionCollection></StackPanel.Transitions>
    <Grid x:Name="Compass" Width="52" Height="52" Background="Transparent" ManipulationMode="TranslateX,TranslateY" AutomationProperties.Name="Compass"
      ToolTipService.ToolTip="Click: north up, or tilt. Drag: turn and tilt.">
      <Border Background="{ThemeResource Surface}" BorderBrush="{ThemeResource Line}" BorderThickness="1" CornerRadius="26"/>
      <Grid IsHitTestVisible="False"><Grid.Projection><PlaneProjection x:Name="CompassTilt"/></Grid.Projection>
        <Canvas Width="44" Height="44" RenderTransformOrigin="0.5,0.5"><Canvas.RenderTransform><RotateTransform x:Name="CompassTurn"/></Canvas.RenderTransform>
          <Path Stroke="{ThemeResource Soft}" StrokeThickness="1.5" StrokeStartLineCap="Round" StrokeEndLineCap="Round"
            Data="M22,39.5 L22,42 M2,22 L4.5,22 M39.5,22 L42,22 M7.9,7.9 L9.6,9.6 M36.1,7.9 L34.4,9.6 M7.9,36.1 L9.6,34.4 M36.1,36.1 L34.4,34.4"/>
          <Path Fill="{ThemeResource Accent}" Data="M22,4 L27.5,22 L16.5,22 Z"/>
          <Path Fill="{ThemeResource Soft}" Opacity="0.75" Data="M22,37 L27.5,22 L16.5,22 Z"/>
        </Canvas>
      </Grid>
    </Grid>
    <Border Margin="0,12,0,0" Width="44" Background="{ThemeResource Surface}" BorderBrush="{ThemeResource Line}" BorderThickness="1" CornerRadius="11">
      <Button x:Name="Locate" Style="{StaticResource Flat}" Height="44" HorizontalContentAlignment="Center" AutomationProperties.Name="My location" ToolTipService.ToolTip="Show where I am and follow. Again: off.">
        <Grid Width="18" Height="18">
          <Path x:Name="LocateFill" Fill="{ThemeResource Accent}" Opacity="0" Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z"/>
          <Path Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z" Stroke="{ThemeResource Ink}" StrokeThickness="1.8" StrokeLineJoin="Round"/>
        </Grid></Button>
    </Border>
    <Border x:Name="Zoom" Margin="0,12,0,0" Width="44" Background="{ThemeResource Surface}" BorderBrush="{ThemeResource Line}" BorderThickness="1" CornerRadius="11">
      <StackPanel>
        <Button x:Name="ZoomIn" Style="{StaticResource Flat}" Height="44" HorizontalContentAlignment="Center" AutomationProperties.Name="Zoom in">
          <Path Data="M8,1 L8,15 M1,8 L15,8" Stroke="{ThemeResource Ink}" StrokeThickness="2" StrokeStartLineCap="Round" StrokeEndLineCap="Round"/></Button>
        <Border Height="1" Margin="10,0" Background="{ThemeResource Line}"/>
        <Button x:Name="ZoomOut" Style="{StaticResource Flat}" Height="44" HorizontalContentAlignment="Center" AutomationProperties.Name="Zoom out">
          <Path Data="M1,1 L15,1" Stroke="{ThemeResource Ink}" StrokeThickness="2" StrokeStartLineCap="Round" StrokeEndLineCap="Round"/></Button>
      </StackPanel>
    </Border>
  </StackPanel>
)" LR"(
  <Border x:Name="Sheet" Background="{ThemeResource Surface}" BorderBrush="{ThemeResource Line}">
    <Border.Transitions><TransitionCollection><EntranceThemeTransition FromHorizontalOffset="0" FromVerticalOffset="60"/></TransitionCollection></Border.Transitions>
    <Border.RenderTransform><TranslateTransform x:Name="SheetSlide"/></Border.RenderTransform>
    <Grid>
      <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
      <Grid x:Name="Header" Background="Transparent" ManipulationMode="TranslateY" Padding="20,24,20,14">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <StackPanel>
          <TextBlock x:Name="Title" FontSize="21" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis" TextLineBounds="Tight"/>
          <TextBlock x:Name="Subtitle" FontSize="12.5" Foreground="{ThemeResource Soft}" TextTrimming="CharacterEllipsis" Margin="0,7,0,0"/>
        </StackPanel>
        <StackPanel Grid.Column="1" Margin="16,0,0,0" VerticalAlignment="Bottom">
          <TextBlock x:Name="ScaleText" FontSize="11.5" Foreground="{ThemeResource Soft}" HorizontalAlignment="Right"/>
          <Border x:Name="ScaleBar" Height="6" Margin="0,2,0,4" HorizontalAlignment="Right" BorderBrush="{ThemeResource Soft}" BorderThickness="1.5,0,1.5,1.5"/>
        </StackPanel>
      </Grid>
      <Button x:Name="Toggle" Style="{StaticResource Flat}" Height="22" Width="64" VerticalAlignment="Top" HorizontalAlignment="Center" HorizontalContentAlignment="Center" AutomationProperties.Name="Places and settings">
        <Path x:Name="Chevron" Data="M0,5 L12,0 L24,5" Stroke="{ThemeResource Soft}" StrokeThickness="3" StrokeStartLineCap="Round" StrokeEndLineCap="Round" StrokeLineJoin="Round"/>
      </Button>
      <ScrollViewer x:Name="ChipsBar" Grid.Row="1" Margin="0,0,0,14" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Disabled">
        <StackPanel Orientation="Horizontal" Padding="20,0,12,0">
          <Button x:Name="SearchOpen" Style="{StaticResource Action}" AutomationProperties.Name="Search"><StackPanel Orientation="Horizontal">
            <Path VerticalAlignment="Center" Margin="0,0,9,0" Stroke="{ThemeResource Ink}" StrokeThickness="2" StrokeEndLineCap="Round" Data="M6.5,1 A5.5,5.5 0 1 0 6.5,12 A5.5,5.5 0 1 0 6.5,1 Z M10.6,10.6 L15,15"/>
            <TextBlock Text="Search" FontSize="14"/></StackPanel></Button>
          <ToggleButton x:Name="ChipFood" Style="{StaticResource Chip}" Content="Food"/>
          <ToggleButton x:Name="ChipFuel" Style="{StaticResource Chip}" Content="Fuel"/>
          <ToggleButton x:Name="ChipStops" Style="{StaticResource Chip}" Content="Stops"/>
          <ToggleButton x:Name="ChipToilets" Style="{StaticResource Chip}" Content="Toilets"/>
        </StackPanel>
      </ScrollViewer>
      <Grid x:Name="SearchBar" Grid.Row="1" Visibility="Collapsed" Margin="20,0,12,14">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <TextBox x:Name="Query" Style="{StaticResource Input}" PlaceholderText="Place, street or kind" IsSpellCheckEnabled="False" IsTextPredictionEnabled="False"/>
        <Button x:Name="SearchClose" Grid.Column="1" Style="{StaticResource Flat}" Height="40" Padding="12,0"><TextBlock Text="Cancel" FontSize="14" Foreground="{ThemeResource Accent}"/></Button>
      </Grid>
      <ScrollViewer x:Name="SpotBar" Grid.Row="1" Visibility="Collapsed" Margin="0,0,0,14" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Disabled">
        <StackPanel Orientation="Horizontal" Padding="20,0,12,0">
          <Button x:Name="SpotSave" Style="{StaticResource Action}" Content="Save"/>
          <Button x:Name="SpotShare" Style="{StaticResource Action}" Content="Share"/>
          <Button x:Name="SpotMeasure" Style="{StaticResource Action}" Content="Measure"/>
          <Button x:Name="SpotClose" Style="{StaticResource Action}" Content="Close"/>
        </StackPanel>
      </ScrollViewer>
      <StackPanel x:Name="MeasureBar" Grid.Row="1" Visibility="Collapsed" Orientation="Horizontal" Margin="20,0,12,14">
        <Button x:Name="MeasureUndo" Style="{StaticResource Action}" Content="Undo"/>
        <Button x:Name="MeasureDone" Style="{StaticResource Action}" Content="Done"/>
      </StackPanel>
)" LR"(
      <ScrollViewer x:Name="Content" Grid.Row="2" Visibility="Collapsed" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto">
        <Grid>
        <StackPanel x:Name="Results" Visibility="Collapsed" Padding="20,0,20,12"/>
        <StackPanel x:Name="Home" Padding="20,0,20,12">
          <Border Height="1" Background="{ThemeResource Line}"/>
          <Grid Margin="0,6,0,2">
            <TextBlock Style="{StaticResource Heading}" Text="Places"/>
            <Button x:Name="Save" Style="{StaticResource Flat}" HorizontalAlignment="Right" Margin="0,0,-10,0" Height="40" Padding="10,0"><TextBlock Text="Save this view" FontSize="13" FontWeight="SemiBold" Foreground="{ThemeResource Accent}"/></Button>
          </Grid>
          <TextBlock x:Name="NoPlaces" FontSize="14" Foreground="{ThemeResource Soft}" TextWrapping="Wrap" Margin="0,0,0,10" Text="Save a view and it waits here for you."/>
          <ScrollViewer x:Name="PlacesRow" Margin="-20,0,-20,10" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Disabled">
            <StackPanel x:Name="Places" Orientation="Horizontal" Padding="20,0,12,0"/>
          </ScrollViewer>
          <TextBlock Style="{StaticResource Heading}" Text="Map" Margin="0,8,0,10"/>
          <Grid Margin="0,0,0,12">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="12"/><ColumnDefinition/><ColumnDefinition Width="12"/><ColumnDefinition/></Grid.ColumnDefinitions>
            <RadioButton x:Name="LookSystem" GroupName="Look" Tag="Like Windows" Style="{StaticResource Choice}"><Grid Width="96" Height="60">%LIGHT%<Grid><Grid.Clip><RectangleGeometry Rect="48,0,48,60"/></Grid.Clip>%DARK%</Grid></Grid></RadioButton>
            <RadioButton x:Name="LookLight" Grid.Column="2" GroupName="Look" Tag="Light" Style="{StaticResource Choice}"><Grid Width="96" Height="60">%LIGHT%</Grid></RadioButton>
            <RadioButton x:Name="LookDark" Grid.Column="4" GroupName="Look" Tag="Dark" Style="{StaticResource Choice}"><Grid Width="96" Height="60">%DARK%</Grid></RadioButton>
          </Grid>
          <Border Height="1" Background="{ThemeResource Line}"/>
          <Button x:Name="SourceRow" Style="{StaticResource Flat}" Margin="-10,4,-10,0" Padding="10,0" Height="48"><Grid><TextBlock Text="Map data" FontSize="15"/><TextBlock x:Name="Source" FontSize="13" Foreground="{ThemeResource Soft}" HorizontalAlignment="Right" VerticalAlignment="Center"/></Grid></Button>
          <Button x:Name="StatsRow" Style="{StaticResource Flat}" Margin="-10,0" Padding="10,0" Height="48"><Grid><TextBlock Text="Frame times" FontSize="15"/><TextBlock x:Name="StatsState" FontSize="13" Foreground="{ThemeResource Soft}" HorizontalAlignment="Right" VerticalAlignment="Center"/></Grid></Button>
          <Button x:Name="LogRow" Style="{StaticResource Flat}" Margin="-10,0" Padding="10,0" Height="48"><TextBlock Text="Log" FontSize="15"/></Button>
        </StackPanel>
        </Grid>
      </ScrollViewer>
    </Grid>
  </Border>
</Grid>
</Grid>)";

// A small map for the choice of a look: ground, water, green, edge of roads, minor roads, major road.
constexpr wchar_t SmallMapXaml[] = LR"(<Border CornerRadius="9" Background="%0"/><Canvas Margin="1" Width="94" Height="58">
<Canvas.Clip><RectangleGeometry Rect="0,0,94,58"/></Canvas.Clip>
<Path Fill="%2" Data="M56,7 L82,5 L79,21 L58,23 Z"/><Path Stroke="%1" StrokeThickness="8" Data="M0,42 C20,33 32,50 54,41 S80,27 94,31"/>
<Path Stroke="%3" StrokeThickness="4" Data="M27,0 L43,58 M50,16 L55,58 M0,26 L32,22"/><Path Stroke="%4" StrokeThickness="2.2" Data="M27,0 L43,58 M50,16 L55,58 M0,26 L32,22"/>
<Path Stroke="%3" StrokeThickness="6" Data="M0,12 C24,24 50,18 94,24"/><Path Stroke="%5" StrokeThickness="4" Data="M0,12 C24,24 50,18 94,24"/></Canvas>)";
constexpr wchar_t const* LightMap[]{ L"#F6F5F2", L"#B5D3E7", L"#DCEBD3", L"#D3CFC7", L"#FFFFFF", L"#FFDF9E" };
constexpr wchar_t const* DarkMap[]{ L"#0B0D10", L"#1B3A55", L"#1A3324", L"#0B0D10", L"#3A424D", L"#7D899A" };
