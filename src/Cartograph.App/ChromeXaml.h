// The look of the app. Read at run time, so the app needs no XAML compiler. Only what build 10240 knows may be used here.
// Flat and square like the system itself, with its own icon font. The colors are those of the map.
#pragma once

constexpr wchar_t ChromeXaml[] = LR"(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
<Grid.Resources><ResourceDictionary>
  <ResourceDictionary.ThemeDictionaries>
    <ResourceDictionary x:Key="Dark">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#E00B0D10"/><GradientStop Offset="0.6" Color="#900B0D10"/><GradientStop Offset="1" Color="#000B0D10"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#0B0D10"/><SolidColorBrush x:Key="Surface" Color="#171B21"/>
      <SolidColorBrush x:Key="Line" Color="#313943"/>
      <SolidColorBrush x:Key="Ink" Color="#E8EAED"/><SolidColorBrush x:Key="Soft" Color="#A3A9B1"/>
      <SolidColorBrush x:Key="Accent" Color="#FF5C9E"/>
      <SolidColorBrush x:Key="Food" Color="#F29B4B"/><SolidColorBrush x:Key="Fuel" Color="#E0C04A"/><SolidColorBrush x:Key="Stops" Color="#4FBF95"/><SolidColorBrush x:Key="Toilets" Color="#B79AE8"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="Light">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#E0F6F5F2"/><GradientStop Offset="0.6" Color="#90F6F5F2"/><GradientStop Offset="1" Color="#00F6F5F2"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#F6F5F2"/><SolidColorBrush x:Key="Surface" Color="#FFFFFF"/>
      <SolidColorBrush x:Key="Line" Color="#D3CFC7"/>
      <SolidColorBrush x:Key="Ink" Color="#23272C"/><SolidColorBrush x:Key="Soft" Color="#5F666E"/>
      <SolidColorBrush x:Key="Accent" Color="#C8186A"/>
      <SolidColorBrush x:Key="Food" Color="#C75B12"/><SolidColorBrush x:Key="Fuel" Color="#8A6D00"/><SolidColorBrush x:Key="Stops" Color="#14795A"/><SolidColorBrush x:Key="Toilets" Color="#6F4BB8"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="HighContrast">
      <SolidColorBrush x:Key="Shade" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Ground" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Surface" Color="{ThemeResource SystemColorWindowColor}"/>
      <SolidColorBrush x:Key="Line" Color="{ThemeResource SystemColorWindowTextColor}"/>
      <SolidColorBrush x:Key="Ink" Color="{ThemeResource SystemColorWindowTextColor}"/><SolidColorBrush x:Key="Soft" Color="{ThemeResource SystemColorWindowTextColor}"/>
      <SolidColorBrush x:Key="Accent" Color="{ThemeResource SystemColorHighlightColor}"/>
      <SolidColorBrush x:Key="Food" Color="#C75B12"/><SolidColorBrush x:Key="Fuel" Color="#8A6D00"/><SolidColorBrush x:Key="Stops" Color="#14795A"/><SolidColorBrush x:Key="Toilets" Color="#6F4BB8"/>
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
        </VisualStateGroup><VisualStateGroup x:Name="FocusStates">
          <VisualState x:Name="Unfocused"/><VisualState x:Name="PointerFocused"/>
          <VisualState x:Name="Focused"><VisualState.Setters><Setter Target="Ring.Opacity" Value="1"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border Background="{TemplateBinding Background}"/>
        <Border x:Name="Hot" Background="{ThemeResource Ink}" Opacity="0"/>
        <Border x:Name="Ring" BorderBrush="{ThemeResource Ink}" BorderThickness="2" Opacity="0"/>
        <ContentPresenter Content="{TemplateBinding Content}" ContentTemplate="{TemplateBinding ContentTemplate}" Foreground="{TemplateBinding Foreground}" Padding="{TemplateBinding Padding}"
          HorizontalContentAlignment="{TemplateBinding HorizontalContentAlignment}" VerticalContentAlignment="{TemplateBinding VerticalContentAlignment}"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
  <Style x:Key="Glyph" TargetType="TextBlock">
    <Setter Property="FontFamily" Value="Segoe MDL2 Assets"/><Setter Property="FontSize" Value="16"/>
    <Setter Property="HorizontalAlignment" Value="Center"/><Setter Property="VerticalAlignment" Value="Center"/>
  </Style>
  <Style x:Key="Tool" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="48"/><Setter Property="Width" Value="48"/><Setter Property="HorizontalContentAlignment" Value="Center"/>
  </Style>
  <Style x:Key="Action" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="48"/><Setter Property="HorizontalContentAlignment" Value="Center"/><Setter Property="FontSize" Value="14"/>
  </Style>
  <Style x:Key="Row" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="56"/><Setter Property="Padding" Value="16,0"/>
  </Style>
  <Style x:Key="Input" TargetType="TextBox">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="FontSize" Value="16"/><Setter Property="Height" Value="48"/><Setter Property="Padding" Value="0,13,12,0"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="TextBox">
      <Grid Background="Transparent">
        <ScrollViewer x:Name="ContentElement" Padding="{TemplateBinding Padding}" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Hidden" ZoomMode="Disabled" IsTabStop="False"/>
        <ContentPresenter x:Name="PlaceholderTextContentPresenter" Content="{TemplateBinding PlaceholderText}" Foreground="{ThemeResource Soft}" Padding="{TemplateBinding Padding}" IsHitTestVisible="False"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
)" LR"(
  <Style x:Key="Filter" TargetType="ToggleButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/>
    <Setter Property="Height" Value="44"/><Setter Property="FontSize" Value="14"/><Setter Property="HorizontalAlignment" Value="Stretch"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ToggleButton">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="Disabled"/><VisualState x:Name="Indeterminate"/>
          <VisualState x:Name="PointerOver"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.07"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.16"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Back.Opacity" Value="1"/><Setter Target="Text.Foreground" Value="{ThemeResource Surface}"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPointerOver"><VisualState.Setters><Setter Target="Back.Opacity" Value="1"/><Setter Target="Text.Foreground" Value="{ThemeResource Surface}"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPressed"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.8"/><Setter Target="Text.Foreground" Value="{ThemeResource Surface}"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border x:Name="Back" Background="{ThemeResource Ink}" Opacity="0"/>
        <ContentPresenter x:Name="Text" Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
)" LR"(
  <ControlTemplate x:Key="TurnStraight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,21 L12,4 M6,10 L12,4 L18,10" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnSlight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M8,21 L8,14 L17,5 M10,5 L17,5 L17,12" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M6,21 L6,12 Q6,9 9,9 L20,9 M15,4 L20,9 L15,14" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnSharp" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M6,21 L6,5 L17,16 M17,8 L17,16 L9,16" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnBack" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M7,21 L7,9 A5,5 0 0 1 17,9 L17,19 M12.5,14.5 L17,19 L21.5,14.5" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRamp" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M7,21 L7,3" Stroke="{ThemeResource Soft}" StrokeThickness="2" Opacity="0.6"/><Path Data="M7,21 L7,15 L17,5 M11,5 L17,5 L17,11" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnMerge" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M15,21 L15,4" Stroke="{ThemeResource Soft}" StrokeThickness="2" Opacity="0.6"/><Path Data="M6,21 L6,16 L15,9 L15,4 M10,9 L15,4 L20,9" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRound" TargetType="ContentControl"><Canvas Width="24" Height="24"><Ellipse Width="22" Height="22" Canvas.Left="1" Canvas.Top="1" Stroke="{ThemeResource Ink}" StrokeThickness="2.5"/><Grid Width="24" Height="24"><ContentPresenter Content="{TemplateBinding Content}" FontSize="12" FontWeight="Bold" Foreground="{ThemeResource Ink}" HorizontalAlignment="Center" VerticalAlignment="Center"/></Grid></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnStart" TargetType="ContentControl"><Canvas Width="24" Height="24"><Ellipse Width="12" Height="12" Canvas.Left="6" Canvas.Top="6" Stroke="{ThemeResource Ink}" StrokeThickness="2.5"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnStop" TargetType="ContentControl"><Canvas Width="24" Height="24"><Ellipse Width="10" Height="10" Canvas.Left="7" Canvas.Top="7" Fill="{ThemeResource Ink}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnFerry" TargetType="ContentControl"><Canvas Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Canvas.Left="2" Canvas.Top="1" Foreground="{ThemeResource Ink}" Text="&#xE7E3;"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnArrive" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,2 C8,2 5,5 5,9 C5,14 12,22 12,22 C12,22 19,14 19,9 C19,5 16,2 12,2 Z M12,6.5 A2.5,2.5 0 1 1 11.99,6.5 Z" Fill="{ThemeResource Accent}"/></Canvas></ControlTemplate>
</ResourceDictionary></Grid.Resources>
)" LR"(
<Grid Background="{ThemeResource Ground}">
  <Grid x:Name="MapHost"/>
  <Border x:Name="Shade" VerticalAlignment="Top" IsHitTestVisible="False" Background="{ThemeResource Shade}"/>

  <Border x:Name="Frame" Visibility="Collapsed" IsHitTestVisible="False" BorderBrush="{ThemeResource Ink}" BorderThickness="2"/>

  <StackPanel x:Name="Scale" IsHitTestVisible="False" Background="{ThemeResource Surface}" Opacity="0.85" Padding="4,1,4,4" HorizontalAlignment="Left" VerticalAlignment="Bottom">
    <TextBlock x:Name="ScaleText" FontSize="11" Foreground="{ThemeResource Ink}"/>
    <Border x:Name="ScaleBar" Height="5" HorizontalAlignment="Left" BorderBrush="{ThemeResource Ink}" BorderThickness="1,0,1,1"/>
  </StackPanel>

  <StackPanel x:Name="Credit" HorizontalAlignment="Right" VerticalAlignment="Bottom">
    <Border x:Name="CreditAll" Visibility="Collapsed" HorizontalAlignment="Right" MaxWidth="280" Background="{ThemeResource Surface}" Padding="12,8,12,10">
      <StackPanel>
        <TextBlock x:Name="OriginAbout" FontSize="13" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" Margin="0,0,0,6"/>
        <TextBlock FontSize="13" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Data &#xA9; <Hyperlink NavigateUri="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</Hyperlink></TextBlock>
        <TextBlock FontSize="13" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Maps &#xA9; <Hyperlink NavigateUri="https://carto.com/attributions">CARTO</Hyperlink>, <Hyperlink NavigateUri="https://openfreemap.org">OpenFreeMap</Hyperlink> &#xA9; <Hyperlink NavigateUri="https://openmaptiles.org">OpenMapTiles</Hyperlink></TextBlock>
      </StackPanel>
    </Border>
    <Button x:Name="CreditOpen" Style="{StaticResource Flat}" HorizontalAlignment="Right" Height="32" AutomationProperties.Name="About this map"><Grid>
      <Border Background="{ThemeResource Surface}" Opacity="0.6" Margin="0,6,0,0"/>
      <StackPanel Orientation="Horizontal" Margin="8,6,6,0">
        <TextBlock x:Name="OriginText" FontSize="11" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="0,0,6,1"/>
        <Grid Width="16" Height="16">
          <Ellipse x:Name="InfoOnline" Stroke="{ThemeResource Soft}" StrokeThickness="1.5"/>
          <Ellipse x:Name="InfoPartly" Stroke="{ThemeResource Stops}" StrokeThickness="2"/>
          <Ellipse x:Name="InfoOffline" Fill="{ThemeResource Stops}"/>
          <TextBlock x:Name="InfoSign" Text="i" FontSize="11" FontWeight="Bold" Foreground="{ThemeResource Ink}" HorizontalAlignment="Center" VerticalAlignment="Center" Margin="0,0,0,1"/>
          <TextBlock x:Name="InfoSignOffline" Text="i" FontSize="11" FontWeight="Bold" Foreground="{ThemeResource Surface}" HorizontalAlignment="Center" VerticalAlignment="Center" Margin="0,0,0,1"/>
        </Grid>
      </StackPanel></Grid></Button>
  </StackPanel>

  <Border x:Name="Stats" Visibility="Collapsed" IsHitTestVisible="False" HorizontalAlignment="Left" VerticalAlignment="Top" Background="{ThemeResource Surface}" Padding="8,6" Opacity="0.92">
    <TextBlock x:Name="StatsText" FontSize="11" Foreground="{ThemeResource Ink}"/>
  </Border>

  <StackPanel x:Name="Tools" HorizontalAlignment="Right" VerticalAlignment="Top">
    <Grid x:Name="Compass" Width="48" Height="48" Background="{ThemeResource Surface}" Margin="0,0,0,8" ManipulationMode="TranslateX,TranslateY" AutomationProperties.Name="Compass"
      ToolTipService.ToolTip="North up. Drag: turn, tilt">
      <Grid IsHitTestVisible="False" HorizontalAlignment="Center" VerticalAlignment="Center"><Grid.Projection><PlaneProjection x:Name="CompassTilt"/></Grid.Projection>
        <Canvas Width="44" Height="44" RenderTransformOrigin="0.5,0.5"><Canvas.RenderTransform><RotateTransform x:Name="CompassTurn"/></Canvas.RenderTransform>
          <Path Fill="{ThemeResource Accent}" Data="M22,5 L28,22 L16,22 Z"/>
          <Path Fill="{ThemeResource Soft}" Data="M22,39 L28,22 L16,22 Z"/>
        </Canvas>
      </Grid>
    </Grid>
    <Border Background="{ThemeResource Surface}">
      <Button x:Name="Locate" Style="{StaticResource Tool}" AutomationProperties.Name="My location" ToolTipService.ToolTip="My location">
        <Grid Width="18" Height="18">
          <Path x:Name="LocateFill" Fill="{ThemeResource Ink}" Opacity="0" Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z"/>
          <Path Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z" Stroke="{ThemeResource Ink}" StrokeThickness="1.5"/>
        </Grid></Button>
    </Border>
    <Border x:Name="LayersTool" Background="{ThemeResource Surface}" Margin="0,8,0,0">
      <Button x:Name="LayersOpen" Style="{StaticResource Tool}" AutomationProperties.Name="Layers" ToolTipService.ToolTip="Layers"><TextBlock Style="{StaticResource Glyph}" Text="&#xE81E;"/></Button>
    </Border>
    <StackPanel x:Name="Zoom" Margin="0,8,0,0" Background="{ThemeResource Surface}">
      <Button x:Name="ZoomIn" Style="{StaticResource Tool}" AutomationProperties.Name="Zoom in"><TextBlock Style="{StaticResource Glyph}" Text="&#xE710;"/></Button>
      <Button x:Name="ZoomOut" Style="{StaticResource Tool}" AutomationProperties.Name="Zoom out"><TextBlock Style="{StaticResource Glyph}" Text="&#xE738;"/></Button>
    </StackPanel>
  </StackPanel>
)"
#include "DriveXaml.h"
LR"(
  <Border x:Name="Sheet" Background="{ThemeResource Surface}">
    <Grid>
      <StackPanel x:Name="HomeBar">
        <Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Button x:Name="SearchOpen" Style="{StaticResource Flat}" Height="48" HorizontalContentAlignment="Left" AutomationProperties.Name="Search"><StackPanel Orientation="Horizontal">
            <TextBlock Style="{StaticResource Glyph}" Width="48" TextAlignment="Center" Text="&#xE721;"/>
            <TextBlock Text="Search" FontSize="16" Foreground="{ThemeResource Soft}" VerticalAlignment="Center"/></StackPanel></Button>
          <Button x:Name="SettingsOpen" Grid.Column="1" Style="{StaticResource Tool}" AutomationProperties.Name="Settings" ToolTipService.ToolTip="Settings"><TextBlock Style="{StaticResource Glyph}" Text="&#xE713;"/></Button>
        </Grid>
        <Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <ToggleButton x:Name="ChipFood" Style="{StaticResource Filter}" AutomationProperties.Name="Food"><StackPanel Orientation="Horizontal">
            <Ellipse Width="9" Height="9" Margin="0,1,6,0" Fill="{ThemeResource Food}"/><TextBlock Text="Food"/></StackPanel></ToggleButton>
          <ToggleButton x:Name="ChipFuel" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="Fuel"><StackPanel Orientation="Horizontal">
            <Ellipse Width="9" Height="9" Margin="0,1,6,0" Fill="{ThemeResource Fuel}"/><TextBlock Text="Fuel"/></StackPanel></ToggleButton>
          <ToggleButton x:Name="ChipStops" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Stops"><StackPanel Orientation="Horizontal">
            <Ellipse Width="9" Height="9" Margin="0,1,6,0" Fill="{ThemeResource Stops}"/><TextBlock Text="Stops"/></StackPanel></ToggleButton>
          <ToggleButton x:Name="ChipToilets" Grid.Column="3" Style="{StaticResource Filter}" AutomationProperties.Name="Toilets"><StackPanel Orientation="Horizontal">
            <Ellipse Width="9" Height="9" Margin="0,1,6,0" Fill="{ThemeResource Toilets}"/><TextBlock Text="Toilets"/></StackPanel></ToggleButton>
        </Grid>
      </StackPanel>

      <Grid x:Name="SearchBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
        <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
          <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="SearchClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
          <TextBox x:Name="Query" Grid.Column="1" Style="{StaticResource Input}" PlaceholderText="Search" IsSpellCheckEnabled="False" IsTextPredictionEnabled="False"/>
        </Grid>
        <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="Results" Padding="0,4"/></ScrollViewer>
      </Grid>

      <Grid x:Name="SpotBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <StackPanel Margin="16,12,0,4">
            <TextBlock x:Name="SpotName" FontSize="20" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" MaxLines="2" TextTrimming="CharacterEllipsis"/>
            <TextBlock x:Name="SpotAbout" FontSize="14" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" Margin="0,2,0,0"/>
            <TextBlock x:Name="SpotAddress" FontSize="14" Foreground="{ThemeResource Soft}" TextWrapping="Wrap" MaxLines="2" TextTrimming="CharacterEllipsis" Margin="0,2,0,0"/>
          </StackPanel>
          <Button x:Name="SpotClose" Grid.Column="1" Style="{StaticResource Tool}" VerticalAlignment="Top" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
        </Grid>
        <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel>
        <TextBlock x:Name="SpotHours" FontSize="14" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" Margin="16,6,16,6" Visibility="Collapsed"/>
        <Button x:Name="SpotPhone" Style="{StaticResource Flat}" Height="40" Padding="16,0" Visibility="Collapsed"><Grid>
          <TextBlock x:Name="SpotPhoneText" FontSize="14" Margin="0,0,28,0" TextTrimming="CharacterEllipsis"/><TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Right" Foreground="{ThemeResource Soft}" Text="&#xE717;"/></Grid></Button>
        <Button x:Name="SpotWeb" Style="{StaticResource Flat}" Height="40" Padding="16,0" Visibility="Collapsed"><Grid>
          <TextBlock x:Name="SpotWebText" FontSize="14" Margin="0,0,28,0" TextTrimming="CharacterEllipsis"/><TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Right" Foreground="{ThemeResource Soft}" Text="&#xE774;"/></Grid></Button>
        <Button x:Name="SpotCopy" Style="{StaticResource Flat}" Height="40" Padding="16,0" ToolTipService.ToolTip="Copy"><Grid>
          <TextBlock x:Name="SpotAt" FontSize="14" Foreground="{ThemeResource Soft}"/>
          <TextBlock x:Name="SpotCopied" Style="{StaticResource Glyph}" HorizontalAlignment="Right" Foreground="{ThemeResource Soft}" Text="&#xE8C8;"/></Grid></Button>
        </StackPanel></ScrollViewer>
        <Grid Grid.Row="2" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="SpotRoute" Style="{StaticResource Action}" Content="Route"/>
          <Button x:Name="SpotSave" Grid.Column="1" Style="{StaticResource Action}" Content="Save"/>
          <Button x:Name="SpotShare" Grid.Column="2" Style="{StaticResource Action}" Content="Share"/>
          <Button x:Name="SpotMeasure" Grid.Column="3" Style="{StaticResource Action}" Content="Measure"/>
        </Grid>
      </Grid>

)" LR"(
      <ScrollViewer x:Name="RouteBar" Visibility="Collapsed" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel>
        <Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
          <Button x:Name="RouteFrom" Style="{StaticResource Flat}" Height="44" Padding="16,0,0,0" AutomationProperties.Name="From"><Grid>
            <Rectangle Width="2" Fill="{ThemeResource Line}" HorizontalAlignment="Left" Margin="7,28,0,0"/>
            <Ellipse Width="12" Height="12" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" HorizontalAlignment="Left" Margin="2,0,0,0"/>
            <TextBlock x:Name="RouteFromText" FontSize="15" Margin="32,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
          <StackPanel x:Name="RouteVias" Grid.Row="1" Grid.ColumnSpan="2"/>
          <Button x:Name="RouteTo" Grid.Row="2" Style="{StaticResource Flat}" Height="44" Padding="16,0,0,0" AutomationProperties.Name="To"><Grid>
            <Rectangle Width="2" Height="14" Fill="{ThemeResource Line}" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="7,0,0,0"/>
            <ContentControl Template="{StaticResource TurnArrive}" IsTabStop="False" HorizontalAlignment="Left" VerticalAlignment="Center" Margin="-4,0,0,0"/>
            <TextBlock x:Name="RouteToText" FontSize="15" Margin="32,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
          <Button x:Name="RouteClose" Grid.Column="1" Style="{StaticResource Tool}" Height="44" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
          <Button x:Name="RouteSwap" Grid.Row="2" Grid.Column="1" Style="{StaticResource Tool}" Height="44" AutomationProperties.Name="The other way round"><TextBlock Style="{StaticResource Glyph}" Text="&#xE8CB;"/></Button>
        </Grid>
        <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,1">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <ToggleButton x:Name="ByCar" Style="{StaticResource Filter}" AutomationProperties.Name="Car"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE804;"/></ToggleButton>
          <ToggleButton x:Name="ByBike" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="Bike"><TextBlock FontFamily="Segoe UI Emoji" IsColorFontEnabled="False" FontSize="20" Margin="0,-6,0,0" Text="&#x1F6B2;"/></ToggleButton>
          <ToggleButton x:Name="OnFoot" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Foot"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE805;"/></ToggleButton>
        </Grid>
          <TextBlock x:Name="RouteTime" FontSize="20" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="16,10,16,0"/>
          <TextBlock x:Name="RouteAbout" FontSize="14" Foreground="{ThemeResource Soft}" TextWrapping="Wrap" Margin="16,2,16,10"/>
          <StackPanel x:Name="RouteOptions"/>
          <Grid x:Name="RouteTools" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
            <Button x:Name="RouteAdd" Style="{StaticResource Action}" AutomationProperties.Name="Add a stop" ToolTipService.ToolTip="Add a stop"><TextBlock Style="{StaticResource Glyph}" Text="&#xE710;"/></Button>
            <Button x:Name="RouteAlong" Grid.Column="1" Style="{StaticResource Action}" AutomationProperties.Name="Along the way" ToolTipService.ToolTip="Along the way"><TextBlock Style="{StaticResource Glyph}" Text="&#xE721;"/></Button>
            <ToggleButton x:Name="RouteTurns" Grid.Column="2" Style="{StaticResource Filter}" Height="48" AutomationProperties.Name="Turns" ToolTipService.ToolTip="Turns"><TextBlock Style="{StaticResource Glyph}" Text="&#xE8FD;"/></ToggleButton>
            <Button x:Name="RouteGo" Grid.Column="3" Style="{StaticResource Action}" Background="{ThemeResource Ink}" AutomationProperties.Name="Go" ToolTipService.ToolTip="Go"><Grid>
              <Path x:Name="RouteGoReal" Width="20" Height="20" Stretch="Uniform" Fill="{ThemeResource Surface}" Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z"/>
              <TextBlock x:Name="RouteGoTry" Style="{StaticResource Glyph}" FontSize="20" Foreground="{ThemeResource Surface}" Text="&#xE768;"/></Grid></Button>
          </Grid>
          <StackPanel x:Name="RouteSteps"/>
      </StackPanel></ScrollViewer>

)" LR"(
      <Grid x:Name="DriveBar" Visibility="Collapsed" Height="76">
        <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <Button x:Name="DriveEnd" Style="{StaticResource Flat}" Width="60" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="End" ToolTipService.ToolTip="End"><TextBlock Style="{StaticResource Glyph}" FontSize="22" Text="&#xE711;"/></Button>
        <Button x:Name="DriveOverview" Grid.Column="1" Style="{StaticResource Flat}" VerticalAlignment="Stretch" AutomationProperties.Name="Overview" ToolTipService.ToolTip="Overview"><StackPanel>
          <TextBlock x:Name="DriveArrival" FontSize="28" FontWeight="SemiBold" Foreground="{ThemeResource Ink}"/>
          <TextBlock x:Name="DriveLeft" FontSize="16" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis"/>
        </StackPanel></Button>
        <Button x:Name="DrivePace" Grid.Column="2" Style="{StaticResource Flat}" Width="68" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Speed"><StackPanel>
          <TextBlock x:Name="DriveSpeed" FontSize="28" FontWeight="SemiBold" HorizontalAlignment="Center"/>
          <TextBlock x:Name="DriveSpeedUnit" FontSize="12" HorizontalAlignment="Center" Text="km/h"/></StackPanel></Button>
        <Button x:Name="DriveSound" Grid.Column="3" Style="{StaticResource Flat}" Width="60" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Voice" ToolTipService.ToolTip="Voice"><TextBlock x:Name="DriveSoundSign" Style="{StaticResource Glyph}" FontSize="22"/></Button>
      </Grid>

      <Grid x:Name="AlongBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
        <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
          <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="AlongClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
          <TextBox x:Name="AlongQuery" Grid.Column="1" Style="{StaticResource Input}" PlaceholderText="Along the way" IsSpellCheckEnabled="False" IsTextPredictionEnabled="False"/>
        </Grid>
        <StackPanel Grid.Row="1">
          <Grid>
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
            <ToggleButton x:Name="AlongFood" Style="{StaticResource Filter}" Content="Food"/>
            <ToggleButton x:Name="AlongFuel" Grid.Column="1" Style="{StaticResource Filter}" Content="Fuel"/>
            <ToggleButton x:Name="AlongStops" Grid.Column="2" Style="{StaticResource Filter}" Content="Stops"/>
            <ToggleButton x:Name="AlongToilets" Grid.Column="3" Style="{StaticResource Filter}" Content="Toilets"/>
          </Grid>
          <Grid Margin="16,4,16,0">
            <Grid.ColumnDefinitions><ColumnDefinition Width="130"/><ColumnDefinition/></Grid.ColumnDefinitions>
            <TextBlock x:Name="DetourText" FontSize="14" VerticalAlignment="Center"/>
            <Slider x:Name="Detour" Grid.Column="1" Minimum="0" Maximum="6" StepFrequency="1" IsThumbToolTipEnabled="False" AutomationProperties.Name="Longest detour"/>
          </Grid>
        </StackPanel>
        <ScrollViewer Grid.Row="2" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="AlongResults"/></ScrollViewer>
      </Grid>

      <StackPanel x:Name="MeasureBar" Visibility="Collapsed">
        <TextBlock x:Name="Measured" FontSize="20" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="16,12,16,0"/>
        <TextBlock Text="Tap the map" FontSize="14" Foreground="{ThemeResource Soft}" Margin="16,2,16,10"/>
        <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="MeasureUndo" Style="{StaticResource Action}" Content="Undo"/>
          <Button x:Name="MeasureDone" Grid.Column="1" Style="{StaticResource Action}" Content="Done"/>
        </Grid>
      </StackPanel>

      <StackPanel x:Name="LayersBar" Visibility="Collapsed">
        <Grid>
          <TextBlock Text="Layers" FontSize="20" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="16,0,48,0"/>
          <Button x:Name="LayersClose" Style="{StaticResource Tool}" HorizontalAlignment="Right" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
        </Grid>
        <Grid Margin="16,0,16,8">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <StackPanel>
            <CheckBox x:Name="LayerFood" Content="Food"/>
            <CheckBox x:Name="LayerShops" Content="Shops"/>
            <CheckBox x:Name="LayerStops" Content="Stops"/>
            <CheckBox x:Name="LayerSights" Content="Sights"/>
          </StackPanel>
          <StackPanel Grid.Column="1">
            <CheckBox x:Name="LayerOther" Content="Other"/>
            <CheckBox x:Name="LayerNumbers" Content="House numbers"/>
            <CheckBox x:Name="LayerBuildings" Content="Buildings"/>
            <CheckBox x:Name="LayerPaths" Content="Paths"/>
          </StackPanel>
        </Grid>
      </StackPanel>

      <StackPanel x:Name="AreaBar" Visibility="Collapsed">
        <TextBlock x:Name="AreaName" FontSize="20" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis" Margin="16,12,16,0"/>
        <TextBlock x:Name="AreaAbout" FontSize="14" Foreground="{ThemeResource Soft}" TextWrapping="Wrap" Margin="16,2,16,10"/>
        <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="AreaCancel" Style="{StaticResource Action}" Content="Cancel"/>
          <Button x:Name="AreaLoad" Grid.Column="1" Style="{StaticResource Action}" Content="Download"/>
        </Grid>
      </StackPanel>
    </Grid>
  </Border>
)" LR"(
  <Grid x:Name="Settings" Visibility="Collapsed" Background="{ThemeResource Ground}">
    <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
    <StackPanel Orientation="Horizontal">
      <Button x:Name="SettingsClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
      <TextBlock Text="Settings" FontSize="20" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="0,0,0,3"/>
    </StackPanel>
    <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto">
      <Grid x:Name="Columns" HorizontalAlignment="Left" Padding="0,0,0,24">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <StackPanel x:Name="Column0" Margin="16,8">
        <TextBlock Text="Offline maps" FontSize="18" Margin="0,8,0,4"/>
        <TextBlock x:Name="NoRegions" TextWrapping="Wrap" Foreground="{ThemeResource Soft}" Text="None yet"/>
        <StackPanel x:Name="Regions" Margin="-16,0"/>
        <TextBlock x:Name="OffersAbout" TextWrapping="Wrap" Margin="0,14,0,0" Visibility="Collapsed"/>
        <StackPanel x:Name="Offers" Margin="-16,0"/>
        <Button x:Name="AreaChoose" Content="Choose area" Margin="0,10,0,0"/>
        </StackPanel>
        <StackPanel x:Name="Column1" Margin="16,8">
        <TextBlock Text="Colors" FontSize="18" Margin="0,8,0,4"/>
        <RadioButton x:Name="LookSystem" GroupName="Look" Content="System"/>
        <RadioButton x:Name="LookLight" GroupName="Look" Content="Light"/>
        <RadioButton x:Name="LookDark" GroupName="Look" Content="Dark"/>
        <TextBlock Text="Map data" FontSize="18" Margin="0,24,0,4"/>
        <TextBlock x:Name="Source" TextWrapping="Wrap" Margin="0,0,0,10"/>
        <Button x:Name="SourceRow"/>
        <StackPanel x:Name="KeyOffline" Margin="0,14,0,0">
          <ToggleSwitch x:Name="KeyAllows" Header="Offline use"/>
          <ToggleSwitch x:Name="KeyGuides" Header="Navigation"/>
          <TextBlock TextWrapping="Wrap" Foreground="{ThemeResource Soft}" FontSize="13" Text="Only if your CARTO terms allow it"/>
        </StackPanel>
        </StackPanel>
        <StackPanel x:Name="Column2" Margin="16,8">
        <TextBlock Text="Diagnostics" FontSize="18" Margin="0,8,0,4"/>
        <ToggleSwitch x:Name="StatsRow" Header="Frame times"/>
        <Button x:Name="LogRow" Content="Log" Margin="0,10,0,0"/>
        <TextBlock x:Name="About" FontSize="12" Foreground="{ThemeResource Soft}" Margin="0,28,0,0"/>
        </StackPanel>
      </Grid>
    </ScrollViewer>
  </Grid>
</Grid>
</Grid>)";
