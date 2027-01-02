// The look of the app. Read at run time, so the app needs no XAML compiler. Only what build 10240 knows may be used here.
// Square like the system itself, with its own icon font. The colors are those of the map. What lies above the map has an edge
// and a shadow (Chrome::CastShadows) and lets the map through (Glass, and Float for buttons and labels); within a panel the bars
// that stay lie above what scrolls (Raised, a tint over Glass).
#pragma once

constexpr wchar_t ChromeXaml[] = LR"(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
<Grid.Resources><ResourceDictionary>
  <ResourceDictionary.ThemeDictionaries>
    <ResourceDictionary x:Key="Dark">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#F00B0D10"/><GradientStop Offset="0.6" Color="#E00B0D10"/><GradientStop Offset="1" Color="#000B0D10"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#0B0D10"/><SolidColorBrush x:Key="Surface" Color="#20262D"/><SolidColorBrush x:Key="Glass" Color="#20262D"/><SolidColorBrush x:Key="Float" Color="#20262D"/>
      <SolidColorBrush x:Key="Line" Color="#3B444F"/><SolidColorBrush x:Key="Edge" Color="#4A5562"/><SolidColorBrush x:Key="Raised" Color="#0EC0D8F0"/>
      <SolidColorBrush x:Key="Ink" Color="#E8EAED"/><SolidColorBrush x:Key="Soft" Color="#B3B9C1"/>
      <SolidColorBrush x:Key="Accent" Color="#FF5C9E"/><SolidColorBrush x:Key="Way" Color="#1F6FE0"/>
      <SolidColorBrush x:Key="Food" Color="#F29B4B"/><SolidColorBrush x:Key="Fuel" Color="#E0C04A"/><SolidColorBrush x:Key="Stops" Color="#4FBF95"/><SolidColorBrush x:Key="Toilets" Color="#B79AE8"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="Light">
      <LinearGradientBrush x:Key="Shade" EndPoint="0,1"><GradientStop Color="#F0F3F5F7"/><GradientStop Offset="0.6" Color="#E0F3F5F7"/><GradientStop Offset="1" Color="#00F3F5F7"/></LinearGradientBrush>
      <SolidColorBrush x:Key="Ground" Color="#F3F5F7"/><SolidColorBrush x:Key="Surface" Color="#FFFFFF"/><SolidColorBrush x:Key="Glass" Color="#FFFFFF"/><SolidColorBrush x:Key="Float" Color="#FFFFFF"/>
      <SolidColorBrush x:Key="Line" Color="#CFD5DB"/><SolidColorBrush x:Key="Edge" Color="#C0C7CE"/><SolidColorBrush x:Key="Raised" Color="#08284058"/>
      <SolidColorBrush x:Key="Ink" Color="#23272C"/><SolidColorBrush x:Key="Soft" Color="#5F666E"/>
      <SolidColorBrush x:Key="Accent" Color="#C8186A"/><SolidColorBrush x:Key="Way" Color="#1F6FE0"/>
      <SolidColorBrush x:Key="Food" Color="#C75B12"/><SolidColorBrush x:Key="Fuel" Color="#8A6D00"/><SolidColorBrush x:Key="Stops" Color="#14795A"/><SolidColorBrush x:Key="Toilets" Color="#6F4BB8"/>
    </ResourceDictionary>
    <ResourceDictionary x:Key="HighContrast">
      <SolidColorBrush x:Key="Shade" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Ground" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Surface" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Glass" Color="{ThemeResource SystemColorWindowColor}"/><SolidColorBrush x:Key="Float" Color="{ThemeResource SystemColorWindowColor}"/>
      <SolidColorBrush x:Key="Line" Color="{ThemeResource SystemColorWindowTextColor}"/><SolidColorBrush x:Key="Edge" Color="{ThemeResource SystemColorWindowTextColor}"/><SolidColorBrush x:Key="Raised" Color="{ThemeResource SystemColorWindowColor}"/>
      <SolidColorBrush x:Key="Ink" Color="{ThemeResource SystemColorWindowTextColor}"/><SolidColorBrush x:Key="Soft" Color="{ThemeResource SystemColorWindowTextColor}"/>
      <SolidColorBrush x:Key="Accent" Color="{ThemeResource SystemColorHighlightColor}"/><SolidColorBrush x:Key="Way" Color="#1F6FE0"/>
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
    <Setter Property="FontFamily" Value="Segoe MDL2 Assets"/><Setter Property="FontSize" Value="18"/>
    <Setter Property="HorizontalAlignment" Value="Center"/><Setter Property="VerticalAlignment" Value="Center"/>
  </Style>
  <Style x:Key="Tool" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="44"/><Setter Property="Width" Value="44"/><Setter Property="HorizontalContentAlignment" Value="Center"/>
  </Style>
  <Style x:Key="Action" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="44"/><Setter Property="HorizontalContentAlignment" Value="Center"/><Setter Property="FontSize" Value="14"/>
  </Style>
  <Style x:Key="Row" TargetType="Button" BasedOn="{StaticResource Flat}">
    <Setter Property="Height" Value="50"/><Setter Property="Padding" Value="14,0"/>
  </Style>
  <Style x:Key="Input" TargetType="TextBox">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="FontSize" Value="15"/><Setter Property="Height" Value="44"/><Setter Property="Padding" Value="0,12,12,0"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="TextBox">
      <Grid Background="Transparent">
        <ScrollViewer x:Name="ContentElement" Padding="{TemplateBinding Padding}" HorizontalScrollMode="Auto" HorizontalScrollBarVisibility="Hidden" VerticalScrollMode="Disabled" VerticalScrollBarVisibility="Hidden" ZoomMode="Disabled" IsTabStop="False"/>
)" LR"(        <ContentPresenter x:Name="PlaceholderTextContentPresenter" Content="{TemplateBinding PlaceholderText}" Foreground="{ThemeResource Soft}" Padding="{TemplateBinding Padding}" IsHitTestVisible="False"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>

  <Style x:Key="Filter" TargetType="ToggleButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/>
    <Setter Property="Height" Value="40"/><Setter Property="FontSize" Value="14"/><Setter Property="HorizontalAlignment" Value="Stretch"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ToggleButton">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="Disabled"/><VisualState x:Name="Indeterminate"/>
          <VisualState x:Name="PointerOver"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.07"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.16"/></VisualState.Setters></VisualState>
          <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.08"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPointerOver"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.12"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPressed"><VisualState.Setters><Setter Target="Back.Opacity" Value="0.2"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <Border x:Name="Back" Background="{ThemeResource Ink}" Opacity="0"/>
        <ContentPresenter Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center"/>
        <Border x:Name="Bar" Height="3" Margin="8,0" Background="{ThemeResource Way}" VerticalAlignment="Bottom" Opacity="0"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>

  <ControlTemplate x:Key="TurnStraight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,21 L12,4 M6,10 L12,4 L18,10" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnSlight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M8,21 L8,14 L17,5 M10,5 L17,5 L17,12" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRight" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M6,21 L6,12 Q6,9 9,9 L20,9 M15,4 L20,9 L15,14" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnSharp" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M6,21 L6,5 L17,16 M17,8 L17,16 L9,16" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnBack" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M7,21 L7,9 A5,5 0 0 1 17,9 L17,19 M12.5,14.5 L17,19 L21.5,14.5" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRamp" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M7,21 L7,3" Stroke="{ThemeResource Soft}" StrokeThickness="2" Opacity="0.6"/><Path Data="M7,21 L7,15 L17,5 M11,5 L17,5 L17,11" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnMerge" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M15,21 L15,4" Stroke="{ThemeResource Soft}" StrokeThickness="2" Opacity="0.6"/><Path Data="M6,21 L6,16 L15,9 L15,4 M10,9 L15,4 L20,9" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnRound" TargetType="ContentControl"><Grid Width="24" Height="24"><Ellipse Width="14" Height="14" Stroke="{ThemeResource Ink}" StrokeThickness="2.2"/><Path Data="M12,18.5 L12,24" Stroke="{ThemeResource Ink}" StrokeThickness="2.5"/><Path Data="M12,5.5 L12,1 M8.5,4 L12,0.8 L15.5,4" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" StrokeLineJoin="Round"><Path.RenderTransform><RotateTransform CenterX="12" CenterY="12" Angle="{Binding Tag, RelativeSource={RelativeSource TemplatedParent}}"/></Path.RenderTransform></Path><ContentPresenter Content="{TemplateBinding Content}" FontSize="9" FontWeight="Bold" Foreground="{ThemeResource Ink}" HorizontalAlignment="Center" VerticalAlignment="Center"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="TurnStart" TargetType="ContentControl"><Canvas Width="24" Height="24"><Ellipse Width="12" Height="12" Canvas.Left="6" Canvas.Top="6" Stroke="{ThemeResource Ink}" StrokeThickness="2.5"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnStop" TargetType="ContentControl"><Canvas Width="24" Height="24"><Ellipse Width="10" Height="10" Canvas.Left="7" Canvas.Top="7" Fill="{ThemeResource Ink}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnFerry" TargetType="ContentControl"><Canvas Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Canvas.Left="2" Canvas.Top="1" Foreground="{ThemeResource Ink}" Text="&#xE7E3;"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="TurnArrive" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,2 C8,2 5,5 5,9 C5,14 12,22 12,22 C12,22 19,14 19,9 C19,5 16,2 12,2 Z M12,6.5 A2.5,2.5 0 1 1 11.99,6.5 Z" Fill="{ThemeResource Accent}"/></Canvas></ControlTemplate>

  <ControlTemplate x:Key="Eye" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2,12 C6,5.5 18,5.5 22,12 C18,18.5 6,18.5 2,12 Z" Stroke="{TemplateBinding Foreground}" StrokeThickness="2" StrokeLineJoin="Round"/><Path Data="M12,9 A3,3 0 1 1 11.99,9 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindFood" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M6,3 L6,8 M8.5,3 L8.5,21 M11,3 L11,8 M6,8 A2.5,2.5 0 0 0 11,8" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8"/><Path Data="M18,3 L18,21 L16.2,21 L16.2,14 L14,14 C14,8 15,4 18,3 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindStop" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE806;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindTrain" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE7C0;"/></Grid></ControlTemplate>
)" LR"(  <ControlTemplate x:Key="KindShop" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE719;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindSchool" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE7BE;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindSight" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE722;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindPath" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE805;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindToilets" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock FontSize="13" FontWeight="Bold" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center" Text="WC"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindParking" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock FontSize="20" FontWeight="Bold" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center" Text="P"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindMoney" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock FontSize="20" FontWeight="Bold" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center" Text="&#x20AC;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="AddNumber" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M9,7 L17,14 L15,14 L15,21 L11,21 L11,16 L7,16 L7,21 L3,21 L3,14 L1,14 Z" Fill="{TemplateBinding Foreground}"/><Path Data="M19,2 L19,10 M15,6 L23,6" Stroke="{TemplateBinding Foreground}" StrokeThickness="2"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindNumber" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock FontSize="15" FontWeight="Bold" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" VerticalAlignment="Center" Text="12"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="KindFuel" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M4,21 L4,4 A1,1 0 0 1 5,3 L13,3 A1,1 0 0 1 14,4 L14,21 Z M6,5.5 L6,10 L12,10 L12,5.5 Z" Fill="{TemplateBinding Foreground}"/><Path Data="M14,12 L16,12 L16,17.5 A1.5,1.5 0 0 0 19,17.5 L19,9 L16,6" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindCharging" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M14,2 L5,13.5 L11,13.5 L9.5,22 L19,10 L12.8,10 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindPlug" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M8.5,2.5 L8.5,8 M15.5,2.5 L15.5,8 M12,17.5 L12,22" Stroke="{TemplateBinding Foreground}" StrokeThickness="2"/><Path Data="M5,8 L19,8 L19,11 A7,7 0 0 1 5,11 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindHydrogen" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M3,4 L3,17 M12,4 L12,17 M3,10.5 L12,10.5" Stroke="{TemplateBinding Foreground}" StrokeThickness="2.4"/><Path Data="M15,14.5 L20,14.5 L20,17.5 L16,17.5 L16,21 L21,21" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindAll" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M4,4 h4 v4 h-4 Z M10,4 h4 v4 h-4 Z M16,4 h4 v4 h-4 Z M4,10 h4 v4 h-4 Z M10,10 h4 v4 h-4 Z M16,10 h4 v4 h-4 Z M4,16 h4 v4 h-4 Z M10,16 h4 v4 h-4 Z M16,16 h4 v4 h-4 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="Bell" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M5,17 L19,17 L17,14 L17,10 A5,5 0 0 0 7,10 L7,14 Z M12,5 L12,3" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/><Path Data="M10,19 L14,19 A2,2 0 0 1 10,19 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindPost" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M3,5.5 L21,5.5 L21,18.5 L3,18.5 Z M3,6.5 L12,13.5 L21,6.5" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindCafe" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M4,7 L17,7 L17,9 L18.5,9 A3,3 0 0 1 18.5,15 L16.6,15 A5,5 0 0 1 12,18 L9,18 A5,5 0 0 1 4,13 Z M17,10.6 L17,13.4 L18.5,13.4 A1.4,1.4 0 0 0 18.5,10.6 Z M4,20 L17,20 L17,21.5 L4,21.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindHotel" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2,5 L2,19 L4,19 L4,16 L20,16 L20,19 L22,19 L22,11 A3,3 0 0 0 19,8 L11,8 L11,13 L4,13 L4,5 Z M7.5,7.5 A2.25,2.25 0 1 1 7.49,7.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindHealth" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M9,3 L15,3 L15,9 L21,9 L21,15 L15,15 L15,21 L9,21 L9,15 L3,15 L3,9 L9,9 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindWorship" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M11,1 L13,1 L13,3 L15,3 L15,5 L13,5 L13,7 L18,12 L18,21 L14,21 L14,16 L10,16 L10,21 L6,21 L6,12 L11,7 L11,5 L9,5 L9,3 L11,3 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindPark" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,2 L18,10 L15,10 L20,17 L13,17 L13,22 L11,22 L11,17 L4,17 L9,10 L6,10 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindCulture" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,2 L21,7 L21,9 L3,9 L3,7 Z M5,10.5 L7.5,10.5 L7.5,17 L5,17 Z M10.75,10.5 L13.25,10.5 L13.25,17 L10.75,17 Z M16.5,10.5 L19,10.5 L19,17 L16.5,17 Z M3,18.5 L21,18.5 L21,21 L3,21 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
)" LR"(  <ControlTemplate x:Key="KindHouse" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,3 L21,11 L18.5,11 L18.5,20 L14,20 L14,14 L10,14 L10,20 L5.5,20 L5.5,11 L3,11 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindWork" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M9,4 L15,4 L15,7 L21,7 L21,19 L3,19 L3,7 L9,7 Z M10.5,5.5 L13.5,5.5 L13.5,7 L10.5,7 Z M3,12 L21,12 L21,13.5 L3,13.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindRoad" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M9.5,3 L11,3 L11,7 L13,7 L13,3 L14.5,3 L19,21 L13,21 L13,17 L11,17 L11,21 L5,21 Z M11,9.5 L11,14 L13,14 L13,9.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindTown" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M3,21 L3,10 L9,10 L9,4 L16,4 L16,8 L21,8 L21,21 Z M11,6.5 L11,8.5 L14,8.5 L14,6.5 Z M11,11 L11,13 L14,13 L14,11 Z M11,15.5 L11,17.5 L14,17.5 L14,15.5 Z M5,13 L5,15 L7,15 L7,13 Z M5,17 L5,19 L7,19 L7,17 Z M17.5,11 L17.5,13 L19.5,13 L19.5,11 Z M17.5,15 L17.5,17 L19.5,17 L19.5,15 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="KindPin" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M12,2 C8,2 5,5 5,9 C5,14 12,22 12,22 C12,22 19,14 19,9 C19,5 16,2 12,2 Z M12,6.5 A2.5,2.5 0 1 1 11.99,6.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="Ruler" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2.5,16.5 L16.5,2.5 L21.5,7.5 L7.5,21.5 Z M6.5,12.5 L9,15 M9.5,9.5 L11.5,11.5 M12.5,6.5 L15,9" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="WayTo" TargetType="ContentControl"><Canvas Width="28" Height="24"><Path Data="M1,12 L11,12 M7,7.5 L11.5,12 L7,16.5" Stroke="{TemplateBinding Foreground}" StrokeThickness="2"/>
    <Path Data="M21,3 C17.7,3 15,5.7 15,9 C15,13 21,21 21,21 C21,21 27,13 27,9 C27,5.7 24.3,3 21,3 Z M21,7 A2.2,2.2 0 1 1 20.99,7 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="WayFrom" TargetType="ContentControl"><Canvas Width="28" Height="24"><Path Data="M15,12 L26,12 M22,7.5 L26.5,12 L22,16.5" Stroke="{TemplateBinding Foreground}" StrokeThickness="2"/>
)" LR"(    <Path Data="M7,3 C3.7,3 1,5.7 1,9 C1,13 7,21 7,21 C7,21 13,13 13,9 C13,5.7 10.3,3 7,3 Z M7,7 A2.2,2.2 0 1 1 6.99,7 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="Axes" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M4,3 L4,20 L21,20" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8"/><Path Data="M4,10 L14,10 L14,20" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.4" StrokeDashArray="1.5,1.5"/><Path Data="M14,7.5 A2.5,2.5 0 1 1 13.99,7.5 Z" Fill="{TemplateBinding Foreground}"/></Canvas></ControlTemplate>
  <Style x:Key="Layer" TargetType="ToggleButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/><Setter Property="Height" Value="58"/>
    <Setter Property="FontSize" Value="12"/><Setter Property="HorizontalAlignment" Value="Stretch"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ToggleButton">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"/><VisualState x:Name="Pressed"/><VisualState x:Name="Disabled"/><VisualState x:Name="Indeterminate"/>
          <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPointerOver"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPressed"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <StackPanel x:Name="Body" Opacity="0.6" VerticalAlignment="Center">
          <ContentControl Template="{Binding Tag, RelativeSource={RelativeSource TemplatedParent}}" Foreground="{TemplateBinding Foreground}" IsTabStop="False" HorizontalAlignment="Center"/>
          <ContentPresenter Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" Margin="0,4,0,0"/>
        </StackPanel>
        <Border x:Name="Bar" Height="3" Margin="8,0" Background="{ThemeResource Way}" VerticalAlignment="Bottom" Opacity="0"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
)" LR"(  <ControlTemplate x:Key="Sliders" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2,7 L9,7 M15,7 L22,7 M2,17 L5,17 M11,17 L22,17 M12,4 A3,3 0 1 1 11.99,4 Z M8,14 A3,3 0 1 1 7.99,14 Z" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="RoadBusy" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE804;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="RoadFerry" TargetType="ContentControl"><Grid Width="24" Height="24"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="{TemplateBinding Foreground}" Text="&#xE7E3;"/></Grid></ControlTemplate>
  <ControlTemplate x:Key="RoadSteps" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2,21 L7,21 L7,16 L12,16 L12,11 L17,11 L17,6 L22,6" Stroke="{TemplateBinding Foreground}" StrokeThickness="2.2" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="RoadUnpaved" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M8,3 L3,21 M16,3 L21,21" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/><Path Fill="{TemplateBinding Foreground}" Data="M11,4 L13,4 L13,6 L11,6 Z M9,9 L11,9 L11,11 L9,11 Z M13,11 L15,11 L15,13 L13,13 Z M8,15 L10,15 L10,17 L8,17 Z M13,17 L15,17 L15,19 L13,19 Z"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="RoadCobbles" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M3,5 L10,5 L10,10 L3,10 Z M13,5 L21,5 L21,10 L13,10 Z M3,13 L6,13 L6,19 L3,19 Z M9,13 L16,13 L16,19 L9,19 Z M19,13 L21,13 L21,19 L19,19 Z" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.6" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="RoadSteep" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M2,20 L22,20 L22,10 Z" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/><Path Data="M5,12 L14,7.5 M10,6.5 L14.5,7.2 L12.5,11.3" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <ControlTemplate x:Key="RoadFalls" TargetType="ContentControl"><Canvas Width="24" Height="24"><Path Data="M22,20 L2,20 L2,10 Z" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/><Path Data="M10,7.5 L19,12 M17.3,7.8 L19.3,12.2 L14.8,13" Stroke="{TemplateBinding Foreground}" StrokeThickness="1.8" StrokeLineJoin="Round"/></Canvas></ControlTemplate>
  <Style x:Key="Avoid" TargetType="ToggleButton">
    <Setter Property="Foreground" Value="{ThemeResource Ink}"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/><Setter Property="Height" Value="58"/>
    <Setter Property="FontSize" Value="12"/><Setter Property="HorizontalAlignment" Value="Stretch"/>
    <Setter Property="Template"><Setter.Value><ControlTemplate TargetType="ToggleButton">
      <Grid Background="Transparent">
        <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
          <VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"/><VisualState x:Name="Pressed"/><VisualState x:Name="Disabled"/><VisualState x:Name="Indeterminate"/>
          <VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/><Setter Target="Strike.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPointerOver"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/><Setter Target="Strike.Opacity" Value="1"/></VisualState.Setters></VisualState>
          <VisualState x:Name="CheckedPressed"><VisualState.Setters><Setter Target="Body.Opacity" Value="1"/><Setter Target="Bar.Opacity" Value="1"/><Setter Target="Strike.Opacity" Value="1"/></VisualState.Setters></VisualState>
        </VisualStateGroup></VisualStateManager.VisualStateGroups>
        <StackPanel x:Name="Body" Opacity="0.6" VerticalAlignment="Center">
          <Grid HorizontalAlignment="Center"><ContentControl Template="{Binding Tag, RelativeSource={RelativeSource TemplatedParent}}" Foreground="{TemplateBinding Foreground}" IsTabStop="False" HorizontalAlignment="Center"/><Path x:Name="Strike" Data="M2,22 L22,2" Stroke="{ThemeResource Accent}" StrokeThickness="2.5" Opacity="0"/></Grid>
          <ContentPresenter Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}" HorizontalAlignment="Center" Margin="0,4,0,0"/>
        </StackPanel>
        <Border x:Name="Bar" Height="3" Margin="8,0" Background="{ThemeResource Way}" VerticalAlignment="Bottom" Opacity="0"/>
      </Grid>
    </ControlTemplate></Setter.Value></Setter>
  </Style>
)" LR"(</ResourceDictionary></Grid.Resources>

<Grid Background="{ThemeResource Ground}">
  <Grid x:Name="MapHost"/>
  <Border x:Name="Shade" VerticalAlignment="Top" IsHitTestVisible="False" Background="{ThemeResource Shade}"/>

  <Border x:Name="WindowButtons" HorizontalAlignment="Right" VerticalAlignment="Top" IsHitTestVisible="False" Background="{ThemeResource Float}"/>

  <Canvas x:Name="Shadows" IsHitTestVisible="False"/>

  <Canvas x:Name="Aim" Visibility="Collapsed" IsHitTestVisible="False" Width="0" Height="0" HorizontalAlignment="Center" VerticalAlignment="Center">
    <Ellipse Canvas.Left="-4" Canvas.Top="-2" Width="8" Height="4" Fill="#60000000"/>
    <Path Data="M0,0 C0,0 -13,-15 -13,-27 A13,13 0 1 1 13,-27 C13,-15 0,0 0,0 Z M0,-32 A5,5 0 1 0 0.01,-32 Z" Fill="{ThemeResource Accent}" Stroke="White" StrokeThickness="1.5"/>
  </Canvas>

  <Border x:Name="Frame" Visibility="Collapsed" IsHitTestVisible="False" BorderBrush="{ThemeResource Ink}" BorderThickness="2"/>

  <Border x:Name="DriveLimit" Visibility="Collapsed" IsHitTestVisible="False" Width="56" Height="56" CornerRadius="28" Background="White" BorderBrush="#C8102E" BorderThickness="7" HorizontalAlignment="Left" VerticalAlignment="Bottom">
    <TextBlock x:Name="DriveLimitText" FontSize="20" FontWeight="Bold" Foreground="Black" HorizontalAlignment="Center" VerticalAlignment="Center"/>
  </Border>
  <StackPanel x:Name="Scale" IsHitTestVisible="False" Background="{ThemeResource Float}" Padding="4,1,4,4" HorizontalAlignment="Left" VerticalAlignment="Bottom">
    <TextBlock x:Name="ScaleText" FontSize="11" Foreground="{ThemeResource Ink}"/>
    <Border x:Name="ScaleBar" Height="5" HorizontalAlignment="Left" BorderBrush="{ThemeResource Ink}" BorderThickness="1,0,1,1"/>
  </StackPanel>

  <StackPanel x:Name="Credit" HorizontalAlignment="Right" VerticalAlignment="Bottom">
    <Border x:Name="CreditAll" Visibility="Collapsed" HorizontalAlignment="Right" MaxWidth="280" Background="{ThemeResource Float}" BorderBrush="{ThemeResource Edge}" BorderThickness="1" Padding="12,8,12,10">
      <StackPanel>
        <TextBlock x:Name="OriginAbout" FontSize="12" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" Margin="0,0,0,6"/>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Data &#xA9; <Hyperlink NavigateUri="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</Hyperlink></TextBlock>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Maps &#xA9; <Hyperlink NavigateUri="https://carto.com/attributions">CARTO</Hyperlink>, <Hyperlink NavigateUri="https://openfreemap.org">OpenFreeMap</Hyperlink> &#xA9; <Hyperlink NavigateUri="https://openmaptiles.org">OpenMapTiles</Hyperlink></TextBlock>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Heights &#xA9; <Hyperlink NavigateUri="https://www.landesvermessung.sachsen.de">GeoSN</Hyperlink>, <Hyperlink NavigateUri="https://www.govdata.de/dl-de/by-2-0">dl-de/by-2-0</Hyperlink>, <Hyperlink NavigateUri="https://mapterhorn.com/attribution">Mapterhorn</Hyperlink></TextBlock>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Online search <Hyperlink NavigateUri="https://photon.komoot.io">Photon</Hyperlink></TextBlock>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Timetables &#xA9; <Hyperlink NavigateUri="https://transitous.org/sources">Transitous and sources</Hyperlink>, <Hyperlink NavigateUri="https://www.delfi.de">DELFI e.V.</Hyperlink>, <Hyperlink NavigateUri="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</Hyperlink></TextBlock>
        <TextBlock FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap">Fuel prices &#xA9; <Hyperlink NavigateUri="https://creativecommons.tankerkoenig.de">Tankerk&#xF6;nig</Hyperlink> (MTS-K, <Hyperlink NavigateUri="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</Hyperlink>), <Hyperlink NavigateUri="https://www.prix-carburants.gouv.fr">prix-carburants.gouv.fr</Hyperlink> (<Hyperlink NavigateUri="https://www.etalab.gouv.fr/licence-ouverte-open-licence/">Licence Ouverte</Hyperlink>), <Hyperlink NavigateUri="https://goriva.si">goriva.si</Hyperlink></TextBlock>
      </StackPanel>
    </Border>
    <Button x:Name="CreditOpen" Style="{StaticResource Flat}" HorizontalAlignment="Right" Height="32" AutomationProperties.Name="Map info"><Grid>
      <Border x:Name="CreditPlate" Background="{ThemeResource Float}" Margin="0,6,0,0"/>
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
    <Grid x:Name="Compass" Width="46" Height="46" Background="{ThemeResource Float}" BorderBrush="{ThemeResource Edge}" BorderThickness="1" Margin="0,0,0,8" ManipulationMode="TranslateX,TranslateY" AutomationProperties.Name="Compass"
      ToolTipService.ToolTip="North up">
      <Grid IsHitTestVisible="False" HorizontalAlignment="Center" VerticalAlignment="Center"><Grid.Projection><PlaneProjection x:Name="CompassTilt"/></Grid.Projection>
        <Canvas Width="44" Height="44" RenderTransformOrigin="0.5,0.5"><Canvas.RenderTransform><RotateTransform x:Name="CompassTurn"/></Canvas.RenderTransform>
          <Path Fill="{ThemeResource Accent}" Data="M22,5 L28,22 L16,22 Z"/>
          <Path Fill="{ThemeResource Soft}" Data="M22,39 L28,22 L16,22 Z"/>
        </Canvas>
      </Grid>
    </Grid>
)" LR"(    <Border x:Name="LocateBox" Background="{ThemeResource Float}" BorderBrush="{ThemeResource Edge}" BorderThickness="1" Margin="0,0,0,8">
      <Button x:Name="Locate" Style="{StaticResource Tool}" AutomationProperties.Name="My location" ToolTipService.ToolTip="My location">
        <Canvas Width="24" Height="24"><Path Data="M12,3 A9,9 0 1 1 11.99,3 Z" Stroke="{ThemeResource Ink}" StrokeThickness="2"/><Path Data="M12,7 A5,5 0 1 1 11.99,7 Z" Fill="{ThemeResource Ink}"/><Path x:Name="LocateFill" Fill="{ThemeResource Way}" Opacity="0" Data="M12,7 A5,5 0 1 1 11.99,7 Z"/></Canvas></Button>
    </Border>
    <StackPanel x:Name="ToolBox" Background="{ThemeResource Float}" BorderBrush="{ThemeResource Edge}" BorderThickness="1">
      <Border x:Name="LayersTool"><Button x:Name="LayersOpen" Style="{StaticResource Tool}" AutomationProperties.Name="Layers" ToolTipService.ToolTip="Layers"><TextBlock Style="{StaticResource Glyph}" Text="&#xE81E;"/></Button></Border>
      <Button x:Name="SettingsOpen" Style="{StaticResource Tool}" AutomationProperties.Name="Settings" ToolTipService.ToolTip="Settings"><TextBlock Style="{StaticResource Glyph}" Text="&#xE713;"/></Button>
    </StackPanel>
    <StackPanel x:Name="Zoom" Margin="0,8,0,0" Background="{ThemeResource Float}" BorderBrush="{ThemeResource Edge}" BorderThickness="1">
      <Button x:Name="ZoomIn" Style="{StaticResource Tool}" AutomationProperties.Name="Zoom in"><TextBlock Style="{StaticResource Glyph}" Text="&#xE710;"/></Button>
      <Button x:Name="ZoomOut" Style="{StaticResource Tool}" AutomationProperties.Name="Zoom out"><TextBlock Style="{StaticResource Glyph}" Text="&#xE738;"/></Button>
    </StackPanel>
  </StackPanel>
)"
#include "DriveXaml.h"
LR"(
  <Border x:Name="Sheet" Background="{ThemeResource Glass}" BorderBrush="{ThemeResource Edge}">
    <Grid>
      <StackPanel x:Name="HomeBar">
        <StackPanel x:Name="Start"><Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Button x:Name="SearchOpen" Style="{StaticResource Flat}" Height="44" HorizontalContentAlignment="Left" AutomationProperties.Name="Search"><StackPanel Orientation="Horizontal">
            <TextBlock Style="{StaticResource Glyph}" Width="44" TextAlignment="Center" Text="&#xE721;"/>
            <TextBlock Text="Search" FontSize="15" Foreground="{ThemeResource Soft}" VerticalAlignment="Center"/></StackPanel></Button>
          <Button x:Name="RouteOpen" Grid.Column="1" Style="{StaticResource Tool}" AutomationProperties.Name="Route" ToolTipService.ToolTip="Route"><ContentControl Template="{StaticResource WayTo}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button>
          <Button x:Name="TracksOpen" Grid.Column="2" Style="{StaticResource Tool}" AutomationProperties.Name="Tracks" ToolTipService.ToolTip="Tracks"><Canvas Width="24" Height="24"><Path Data="M5,16 C5,9 10,8 12,12 C14,16 19,15 19,8" Stroke="{ThemeResource Ink}" StrokeThickness="2"/><Path Data="M5,16 A2.5,2.5 0 1 1 4.99,16 Z M19,3 A2.5,2.5 0 1 1 18.99,3 Z" Fill="{ThemeResource Ink}"/><Ellipse x:Name="TracksOn" Width="9" Height="9" Canvas.Left="16" Canvas.Top="15" Fill="{ThemeResource Accent}" Opacity="0"/></Canvas></Button>
        </Grid>
        <Grid Margin="4,0" Height="50"><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Grid x:Name="Chips"/>
          <Button x:Name="ChipsAll" Grid.Column="1" Style="{StaticResource Tool}" Width="50" Height="50" AutomationProperties.Name="All categories" ToolTipService.ToolTip="All categories"><ContentControl Template="{StaticResource KindAll}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button>
        </Grid></StackPanel>
        <Grid x:Name="NearHead" Visibility="Collapsed" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
            <Grid Height="50" Margin="14,0,0,0"><Grid.ColumnDefinitions><ColumnDefinition Width="44"/><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
              <Border x:Name="NearTile" HorizontalAlignment="Left" VerticalAlignment="Center"/>
              <StackPanel Grid.Column="1" VerticalAlignment="Center"><TextBlock x:Name="NearName" FontSize="15" FontWeight="SemiBold" Foreground="{ThemeResource Ink}"/><TextBlock x:Name="NearCount" FontSize="12" Foreground="{ThemeResource Soft}" TextTrimming="CharacterEllipsis"/></StackPanel>
              <Button x:Name="NearFold" Grid.Column="2" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="List" ToolTipService.ToolTip="List"><TextBlock x:Name="NearFoldSign" Style="{StaticResource Glyph}" Text="&#xE70D;"/></Button></Grid>
            <Button x:Name="NearClose" Grid.Column="1" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="Close" ToolTipService.ToolTip="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
          </Grid>
        <ScrollViewer x:Name="NearScroll" Visibility="Collapsed" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="NearList"/></ScrollViewer>
      </StackPanel>

)" LR"(      <Grid x:Name="SearchBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
        <Grid Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
          <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Button x:Name="QueryClear" Grid.Column="2" Style="{StaticResource Tool}" Visibility="Collapsed" AutomationProperties.Name="Clear" ToolTipService.ToolTip="Clear"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
          <Button x:Name="QueryHere" Grid.Column="3" Style="{StaticResource Tool}" Visibility="Collapsed" AutomationProperties.Name="My location" ToolTipService.ToolTip="My location"><Canvas Width="24" Height="24"><Path Data="M12,3 A9,9 0 1 1 11.99,3 Z" Stroke="{ThemeResource Ink}" StrokeThickness="2"/><Path Data="M12,7 A5,5 0 1 1 11.99,7 Z" Fill="{ThemeResource Ink}"/></Canvas></Button>
          <Button x:Name="SearchClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
          <TextBox x:Name="Query" Grid.Column="1" Style="{StaticResource Input}" PlaceholderText="Search" IsSpellCheckEnabled="False" IsTextPredictionEnabled="False"/>
        </Grid>
        <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="Results" Padding="0,4"/></ScrollViewer>
      </Grid>

      <Grid x:Name="SpotBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <Grid>
          <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Border x:Name="SpotTile" Width="32" Height="32" Margin="14,10,12,10" VerticalAlignment="Top"><ContentControl x:Name="SpotSign" Foreground="White" IsTabStop="False" HorizontalAlignment="Center" VerticalAlignment="Center"/></Border>
          <StackPanel Grid.Column="1" Margin="0,8,0,12">
            <TextBlock x:Name="SpotName" FontSize="18" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" MaxLines="2" TextTrimming="CharacterEllipsis"/>
            <TextBox x:Name="SpotNameBox" Style="{StaticResource Input}" Visibility="Collapsed" Height="32" Padding="0,5,0,0" FontSize="18" MaxLength="80"/>
            <StackPanel x:Name="SpotDaily" Orientation="Horizontal" Visibility="Collapsed" Margin="-12,0,0,0"><Button x:Name="SpotHome" Style="{StaticResource Tool}" IsTabStop="False" AutomationProperties.Name="Home" ToolTipService.ToolTip="Home"><ContentControl Template="{StaticResource KindHouse}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button><Button x:Name="SpotWork" Style="{StaticResource Tool}" IsTabStop="False" AutomationProperties.Name="Work" ToolTipService.ToolTip="Work"><ContentControl Template="{StaticResource KindWork}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button><Button x:Name="SpotCar" Style="{StaticResource Tool}" IsTabStop="False" AutomationProperties.Name="My car" ToolTipService.ToolTip="My car"><ContentControl Template="{StaticResource KindParking}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button></StackPanel>
            <TextBlock x:Name="SpotAbout" FontSize="13" Foreground="{ThemeResource Soft}" TextWrapping="Wrap"/>
)" LR"(            <TextBlock x:Name="SpotAddress" FontSize="13" Margin="0,2,0,0" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" MaxLines="2" TextTrimming="CharacterEllipsis"/>
          </StackPanel>
)" LR"(          <Button x:Name="SpotRename" Grid.Column="2" Style="{StaticResource Tool}" Visibility="Collapsed" VerticalAlignment="Top" AutomationProperties.Name="Rename" ToolTipService.ToolTip="Rename"><TextBlock Style="{StaticResource Glyph}" Text="&#xE70F;"/></Button>
          <Button x:Name="SpotClose" ToolTipService.ToolTip="Close" Grid.Column="3" Style="{StaticResource Tool}" VerticalAlignment="Top" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
        </Grid>
)" LR"(        <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel>
        <StackPanel x:Name="DepartTime" Visibility="Collapsed">
          <Button x:Name="DepartWhen" Style="{StaticResource Row}" Height="40" AutomationProperties.Name="Time"><Grid>
            <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE823;"/><TextBlock x:Name="DepartWhenText" FontSize="14" VerticalAlignment="Center" Margin="30,0,0,0"/></Grid></Button>
          <StackPanel x:Name="DepartPanel" Visibility="Collapsed" Margin="14,0,14,12">
            <CalendarDatePicker x:Name="DepartDay" HorizontalAlignment="Stretch" Margin="0,0,0,8" AutomationProperties.Name="Date"/>
            <TimePicker x:Name="DepartClock" ClockIdentifier="24HourClock" HorizontalAlignment="Stretch" MinWidth="0" Width="NaN" AutomationProperties.Name="Time"/>
            <Button x:Name="DepartNow" Style="{StaticResource Action}" Height="40" Content="Now"/>
          </StackPanel>
        </StackPanel>
        <StackPanel x:Name="SpotDepartures"/>
)" LR"(        <StackPanel x:Name="SpotSells"/>
        <Grid x:Name="SpotHoursRow" Padding="14,4,14,8" Visibility="Collapsed">
          <TextBlock Style="{StaticResource Glyph}" Width="32" TextAlignment="Center" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="0,1,0,0" Foreground="{ThemeResource Soft}" Text="&#xE823;"/>
          <StackPanel Margin="44,0,0,0"><TextBlock x:Name="SpotOpen" FontSize="14" FontWeight="SemiBold" Foreground="{ThemeResource Stops}"/><TextBlock x:Name="SpotClosed" FontSize="14" FontWeight="SemiBold" Foreground="{ThemeResource Accent}"/><TextBlock x:Name="SpotHours" FontSize="14" Foreground="{ThemeResource Ink}" TextWrapping="Wrap"/></StackPanel></Grid>
        <Button x:Name="SpotPhone" Style="{StaticResource Flat}" Height="40" Padding="14,0" Visibility="Collapsed"><Grid>
          <TextBlock Style="{StaticResource Glyph}" Width="32" TextAlignment="Center" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE717;"/><TextBlock x:Name="SpotPhoneText" FontSize="14" Margin="44,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
        <Button x:Name="SpotWeb" Style="{StaticResource Flat}" Height="40" Padding="14,0" Visibility="Collapsed"><Grid>
          <TextBlock Style="{StaticResource Glyph}" Width="32" TextAlignment="Center" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE774;"/><TextBlock x:Name="SpotWebText" FontSize="14" Margin="44,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
        <StackPanel x:Name="SpotMore"/>
        <Button x:Name="SpotCopy" Style="{StaticResource Flat}" Height="40" Padding="14,0" Visibility="Collapsed" AutomationProperties.Name="Copy coordinates" ToolTipService.ToolTip="Copy"><Grid>
          <TextBlock x:Name="SpotCopied" Style="{StaticResource Glyph}" Width="32" TextAlignment="Center" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8C8;"/>
          <TextBlock x:Name="SpotAt" FontSize="14" Margin="44,0,0,0" VerticalAlignment="Center"/></Grid></Button>
        <Border Height="8"/>
        </StackPanel></ScrollViewer>
        <Grid x:Name="SpotActions" Grid.Row="2" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition Width="1.5*"/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="SpotStop" Grid.Column="0" Visibility="Collapsed" Style="{StaticResource Action}" Height="46" Background="{ThemeResource Way}" AutomationProperties.Name="Add stop" ToolTipService.ToolTip="Add stop"><TextBlock x:Name="SpotStopSign" Style="{StaticResource Glyph}" FontSize="20" Foreground="White" Text="&#xE710;"/></Button>
          <Button x:Name="SpotRoute" Grid.Column="0" Style="{StaticResource Action}" Height="46" Background="{ThemeResource Way}" AutomationProperties.Name="Route to here" ToolTipService.ToolTip="Route to here"><ContentControl x:Name="SpotRouteSign" Template="{StaticResource WayTo}" Foreground="White" IsTabStop="False"/></Button>
          <Button x:Name="SpotFrom" Grid.Column="1" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Route from here" ToolTipService.ToolTip="Route from here"><ContentControl x:Name="SpotFromSign" Template="{StaticResource WayFrom}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button>
          <Button x:Name="SpotSave" Grid.Column="2" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Save" ToolTipService.ToolTip="Save"><TextBlock x:Name="SpotSaveSign" Style="{StaticResource Glyph}" FontSize="20" Text="&#xE734;"/></Button>
          <Button x:Name="SpotShare" Grid.Column="3" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Share" ToolTipService.ToolTip="Share"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE72D;"/></Button>
          <Button x:Name="SpotPin" Grid.Column="4" Visibility="Collapsed" Style="{StaticResource Action}" Height="46"><TextBlock x:Name="SpotPinSign" Style="{StaticResource Glyph}" FontSize="20" Text="&#xE718;"/></Button>
          <Button x:Name="SpotMeasure" Grid.Column="4" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Measure" ToolTipService.ToolTip="Measure"><ContentControl Template="{StaticResource Ruler}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button>
          <Button x:Name="SpotWhere" Grid.Column="5" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Coordinates" ToolTipService.ToolTip="Coordinates"><ContentControl Template="{StaticResource Axes}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></Button>
        </Grid>
      </Grid>


      <Grid x:Name="RouteBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <Grid Background="{ThemeResource Raised}">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
          <Button x:Name="RouteFrom" Style="{StaticResource Flat}" Height="40" Padding="14,0,0,0" AutomationProperties.Name="From"><Grid>
            <Rectangle Width="2" Fill="{ThemeResource Line}" HorizontalAlignment="Left" Margin="7,28,0,0"/>
            <Ellipse Width="12" Height="12" Stroke="{ThemeResource Ink}" StrokeThickness="2.5" HorizontalAlignment="Left" Margin="2,0,0,0"/>
            <TextBlock x:Name="RouteFromText" FontSize="14" Margin="30,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
          <ScrollViewer Grid.Row="1" Grid.ColumnSpan="3" MaxHeight="110" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="RouteVias"/></ScrollViewer>
          <Button x:Name="RouteTo" Grid.Row="2" Style="{StaticResource Flat}" Height="40" Padding="14,0,0,0" AutomationProperties.Name="To"><Grid>
            <Rectangle Width="2" Height="8" Fill="{ThemeResource Line}" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="7,0,0,0"/>
            <ContentControl Template="{StaticResource TurnArrive}" IsTabStop="False" HorizontalAlignment="Left" VerticalAlignment="Center" Margin="-4,0,0,0"/>
            <TextBlock x:Name="RouteToText" FontSize="14" Margin="30,0,0,0" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/></Grid></Button>
          <Button x:Name="RouteFromHere" Grid.Column="1" Style="{StaticResource Tool}" Height="40" AutomationProperties.Name="My location" ToolTipService.ToolTip="My location"><Canvas Width="24" Height="24"><Path Data="M12,3 A9,9 0 1 1 11.99,3 Z" Stroke="{ThemeResource Ink}" StrokeThickness="2"/><Path Data="M12,7 A5,5 0 1 1 11.99,7 Z" Fill="{ThemeResource Ink}"/><Path x:Name="RouteFromDot" Fill="{ThemeResource Way}" Opacity="0" Data="M12,7 A5,5 0 1 1 11.99,7 Z"/></Canvas></Button>
)" LR"(          <Button x:Name="RouteClose" ToolTipService.ToolTip="Close" Grid.Column="2" Style="{StaticResource Tool}" Height="40" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
          <Button x:Name="RouteToHere" Grid.Row="2" Grid.Column="1" Style="{StaticResource Tool}" Height="40" AutomationProperties.Name="My location" ToolTipService.ToolTip="My location"><Canvas Width="24" Height="24"><Path Data="M12,3 A9,9 0 1 1 11.99,3 Z" Stroke="{ThemeResource Ink}" StrokeThickness="2"/><Path Data="M12,7 A5,5 0 1 1 11.99,7 Z" Fill="{ThemeResource Ink}"/><Path x:Name="RouteToDot" Fill="{ThemeResource Way}" Opacity="0" Data="M12,7 A5,5 0 1 1 11.99,7 Z"/></Canvas></Button>
          <Button x:Name="RouteSwap" ToolTipService.ToolTip="Reverse" Grid.Row="2" Grid.Column="2" Style="{StaticResource Tool}" Height="40" AutomationProperties.Name="Reverse"><TextBlock Style="{StaticResource Glyph}" Text="&#xE8CB;"/></Button>
        </Grid>
        <Grid Grid.Row="1" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,1">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <ToggleButton x:Name="ByTransit" Grid.Column="3" Style="{StaticResource Filter}" AutomationProperties.Name="Public transport" ToolTipService.ToolTip="Public transport"><ContentControl Template="{StaticResource KindStop}" Foreground="{ThemeResource Ink}" IsTabStop="False"/></ToggleButton>
          <ToggleButton x:Name="ByCar" ToolTipService.ToolTip="Car" Style="{StaticResource Filter}" AutomationProperties.Name="Car"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE804;"/></ToggleButton>
          <ToggleButton x:Name="ByBike" ToolTipService.ToolTip="Bike" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="Bike"><Canvas Width="24" Height="24"><Path Data="M5.5,11.5 A4,4 0 1 1 5.49,11.5 Z M18.5,11.5 A4,4 0 1 1 18.49,11.5 Z M5.5,15.5 L9,8.5 L16,8.5 L12,15.5 Z M8,6 L12,15.5 M6.5,6 L9.5,6 M18.5,15.5 L15,5.5 L17.5,5.5" Stroke="{ThemeResource Ink}" StrokeThickness="1.4" StrokeLineJoin="Round"/></Canvas></ToggleButton>
          <ToggleButton x:Name="OnFoot" ToolTipService.ToolTip="Walk" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Walk"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE805;"/></ToggleButton>
          <ToggleButton x:Name="RouteAvoid" Grid.Column="4" Width="50" Style="{StaticResource Filter}" AutomationProperties.Name="Route options" ToolTipService.ToolTip="Route options"><Grid><ContentControl x:Name="AvoidNone" Template="{StaticResource Sliders}" Foreground="{ThemeResource Ink}" IsTabStop="False"/><ContentControl x:Name="AvoidSome" Template="{StaticResource Sliders}" Foreground="{ThemeResource Way}" IsTabStop="False" Visibility="Collapsed"/></Grid></ToggleButton>
        </Grid>
)" LR"(        <ScrollViewer x:Name="RouteScroll" Grid.Row="2" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel>
          <Border x:Name="AvoidBar" Visibility="Collapsed" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1"><StackPanel>
            <StackPanel x:Name="AvoidPanel"/>
            <TextBlock x:Name="AvoidAbout" Text="Update offline map" FontSize="13" Foreground="{ThemeResource Accent}" Margin="44,0,14,4" Visibility="Collapsed"/>
            <Button x:Name="AvoidKeep" Style="{StaticResource Row}" Height="40" Visibility="Collapsed"><Grid>
              <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE718;"/><TextBlock Text="Set as default" FontSize="14" VerticalAlignment="Center" Margin="30,0,0,0"/></Grid></Button>
          </StackPanel></Border>
          <StackPanel x:Name="TripTime" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
            <Button x:Name="TripWhen" Style="{StaticResource Row}" Height="40" AutomationProperties.Name="Time"><Grid>
              <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE823;"/><TextBlock x:Name="TripWhenText" FontSize="14" VerticalAlignment="Center" Margin="30,0,0,0"/></Grid></Button>
            <StackPanel x:Name="TripPanel" Visibility="Collapsed" Margin="0,0,0,12">
              <Grid Margin="14,0,14,8">
                <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
                <ToggleButton x:Name="TripLeave" Style="{StaticResource Filter}" Content="Leave at"/>
                <ToggleButton x:Name="TripArrive" Grid.Column="1" Style="{StaticResource Filter}" Content="Arrive by"/>
                <Button x:Name="TripNow" Grid.Column="2" Style="{StaticResource Action}" Height="40" Content="Now"/>
              </Grid>
              <CalendarDatePicker x:Name="TripDay" HorizontalAlignment="Stretch" Margin="14,0,14,8" AutomationProperties.Name="Date"/>
              <TimePicker x:Name="TripClock" ClockIdentifier="24HourClock" HorizontalAlignment="Stretch" MinWidth="0" Width="NaN" Margin="14,0" AutomationProperties.Name="Time"/>
            </StackPanel>
          </StackPanel>
          <StackPanel x:Name="RouteState" Margin="14,12">
            <TextBlock x:Name="RouteTime" FontSize="14" Foreground="{ThemeResource Ink}" TextWrapping="Wrap"/>
            <TextBlock x:Name="RouteAbout" FontSize="13" Foreground="{ThemeResource Soft}" TextWrapping="Wrap"/>
            <Button x:Name="RouteMaps" Style="{StaticResource Row}" Height="44" Margin="-14,6,-14,-12" Visibility="Collapsed"><Grid>
              <TextBlock Style="{StaticResource Glyph}" Text="&#xE896;" HorizontalAlignment="Left"/><TextBlock Text="Offline maps" FontSize="14" Margin="30,0,0,0" VerticalAlignment="Center"/></Grid></Button>
          </StackPanel>
          <StackPanel x:Name="RouteOptions"/>
          <StackPanel x:Name="RouteSteps"/>
        </StackPanel></ScrollViewer>
)" LR"(          <Grid x:Name="RouteTools" Grid.Row="3" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
            <Button x:Name="RouteAdd" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Add stop" ToolTipService.ToolTip="Add stop"><TextBlock Style="{StaticResource Glyph}" Text="&#xE710;"/></Button>
            <Button x:Name="RouteAlong" Grid.Column="1" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Search along route" ToolTipService.ToolTip="Search along route"><TextBlock Style="{StaticResource Glyph}" Text="&#xE721;"/></Button>
            <ToggleButton x:Name="RouteTurns" Grid.Column="2" Style="{StaticResource Filter}" Height="46" AutomationProperties.Name="Turns" ToolTipService.ToolTip="Turns"><TextBlock Style="{StaticResource Glyph}" Text="&#xE8FD;"/></ToggleButton>
            <Button x:Name="RouteGo" Grid.Column="3" Style="{StaticResource Action}" Height="46" Background="{ThemeResource Way}" AutomationProperties.Name="Go" ToolTipService.ToolTip="Go"><Grid>
              <Path x:Name="RouteGoReal" Width="20" Height="20" Stretch="Uniform" Fill="White" Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z"/>
              <ContentControl x:Name="RouteGoLook" Template="{StaticResource Eye}" Foreground="White" IsTabStop="False"/></Grid></Button>
          </Grid>
      </Grid>


      <Grid x:Name="DriveBar" Visibility="Collapsed" Height="76">
        <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <Button x:Name="DriveEnd" Style="{StaticResource Flat}" Width="52" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="End" ToolTipService.ToolTip="End"><TextBlock Style="{StaticResource Glyph}" FontSize="22" Text="&#xE711;"/></Button>
        <Button x:Name="DriveOverview" Grid.Column="1" Style="{StaticResource Flat}" VerticalAlignment="Stretch" AutomationProperties.Name="Overview" ToolTipService.ToolTip="Overview"><StackPanel>
          <TextBlock x:Name="DriveArrival" FontSize="25" FontWeight="SemiBold" Foreground="{ThemeResource Ink}"/>
          <TextBlock x:Name="DriveLeft" FontSize="15" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis"/>
        </StackPanel></Button>
        <Button x:Name="DrivePace" Grid.Column="2" Style="{StaticResource Flat}" Width="56" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Speed"><StackPanel>
          <TextBlock x:Name="DriveSpeed" FontSize="25" FontWeight="SemiBold" HorizontalAlignment="Center"/>
          <TextBlock x:Name="DriveSpeedUnit" FontSize="12" HorizontalAlignment="Center" Text="km/h"/></StackPanel></Button>
        <Button x:Name="DriveSound" Grid.Column="3" Style="{StaticResource Flat}" Width="48" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Voice" ToolTipService.ToolTip="Voice"><TextBlock x:Name="DriveSoundSign" Style="{StaticResource Glyph}" FontSize="22"/></Button>
        <Button x:Name="DriveBack" Grid.Column="2" Style="{StaticResource Flat}" Width="52" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Back" ToolTipService.ToolTip="Back"><TextBlock Style="{StaticResource Glyph}" FontSize="22" Text="&#xE76B;"/></Button>
        <Button x:Name="DriveNext" Grid.Column="3" Style="{StaticResource Flat}" Width="52" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Next" ToolTipService.ToolTip="Next"><TextBlock Style="{StaticResource Glyph}" FontSize="22" Text="&#xE76C;"/></Button>
        <Button x:Name="DriveSearch" Grid.Column="4" Style="{StaticResource Flat}" Width="48" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" AutomationProperties.Name="Search along route" ToolTipService.ToolTip="Search along route"><TextBlock Style="{StaticResource Glyph}" FontSize="22" Text="&#xE721;"/></Button>
        <Button x:Name="DriveLive" Grid.Column="4" Style="{StaticResource Flat}" Width="64" HorizontalContentAlignment="Center" VerticalAlignment="Stretch" Background="{ThemeResource Way}" AutomationProperties.Name="Start from here" ToolTipService.ToolTip="Start from here"><Path Width="22" Height="22" Stretch="Uniform" Fill="White" Data="M16.5,1.5 L1.5,8 L8,10 L10,16.5 Z"/></Button>
      </Grid>

)"
#include "TracksXaml.h"
LR"(      <Grid x:Name="AlongBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
        <Grid Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
          <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="AlongClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
          <TextBox x:Name="AlongQuery" Grid.Column="1" Style="{StaticResource Input}" PlaceholderText="Search along route" IsSpellCheckEnabled="False" IsTextPredictionEnabled="False"/>
        </Grid>
        <StackPanel Grid.Row="1">
          <Grid x:Name="KindHead" Visibility="Collapsed" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
            <Grid Height="50" Margin="14,0,0,0"><Grid.ColumnDefinitions><ColumnDefinition Width="44"/><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
              <Border x:Name="KindTile" HorizontalAlignment="Left" VerticalAlignment="Center"/>
              <StackPanel Grid.Column="1" VerticalAlignment="Center"><TextBlock x:Name="KindName" FontSize="15" FontWeight="SemiBold" Foreground="{ThemeResource Ink}"/><TextBlock x:Name="KindCount" FontSize="12" Foreground="{ThemeResource Soft}" TextTrimming="CharacterEllipsis"/></StackPanel>
              </Grid>
            <Button x:Name="KindClose" Grid.Column="1" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="Close" ToolTipService.ToolTip="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
          </Grid>
)" LR"(          <Grid x:Name="DetourRow" Margin="14,4,14,0">
            <Grid.ColumnDefinitions><ColumnDefinition Width="128"/><ColumnDefinition/></Grid.ColumnDefinitions>
            <TextBlock x:Name="DetourText" FontSize="13" VerticalAlignment="Center"/>
            <Slider x:Name="Detour" Grid.Column="1" Minimum="0" Maximum="7" StepFrequency="1" IsThumbToolTipEnabled="False" AutomationProperties.Name="Maximum detour"/>
          </Grid>
        </StackPanel>
        <ScrollViewer x:Name="AlongScroll" Grid.Row="2" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="AlongResults"/></ScrollViewer>
      </Grid>

      <Grid x:Name="MeasureBar" Visibility="Collapsed" Height="58">
        <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <ContentControl Template="{StaticResource Ruler}" Foreground="{ThemeResource Accent}" IsTabStop="False" Margin="12,0" VerticalAlignment="Center"/>
        <TextBlock x:Name="Measured" Grid.Column="1" FontSize="22" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" VerticalAlignment="Center"/>
        <Button x:Name="MeasureUndo" Grid.Column="2" Style="{StaticResource Tool}" Height="58" AutomationProperties.Name="Undo" ToolTipService.ToolTip="Undo"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE7A7;"/></Button>
        <Button x:Name="MeasureDone" Grid.Column="3" Style="{StaticResource Tool}" Height="58" AutomationProperties.Name="Done" ToolTipService.ToolTip="Done"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE711;"/></Button>
      </Grid>

      <Grid x:Name="LayersBar" Visibility="Collapsed" Padding="0,0,0,8">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <ScrollViewer VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><Grid x:Name="LayerGrid">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        </Grid></ScrollViewer>
        <Button x:Name="LayersClose" ToolTipService.ToolTip="Close" Grid.Column="1" Style="{StaticResource Tool}" VerticalAlignment="Top" AutomationProperties.Name="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
      </Grid>

      <Grid x:Name="AimBar" Visibility="Collapsed" MinHeight="58">
        <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <ContentControl x:Name="AimSign" Margin="12,0,0,0" Foreground="{ThemeResource Ink}" IsTabStop="False" VerticalAlignment="Center"/>
        <StackPanel Grid.Column="1" Margin="12,8,0,8" VerticalAlignment="Center">
          <TextBlock x:Name="AimName" FontSize="15" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis"/>
          <TextBlock x:Name="AimAt" FontSize="12" Foreground="{ThemeResource Soft}" TextTrimming="CharacterEllipsis"/>
        </StackPanel>
        <Button x:Name="AimCancel" Grid.Column="2" Style="{StaticResource Tool}" Height="58" AutomationProperties.Name="Cancel" ToolTipService.ToolTip="Cancel"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE711;"/></Button>
        <Button x:Name="AimDone" Grid.Column="3" Style="{StaticResource Tool}" Width="58" Height="58" Background="{ThemeResource Way}" AutomationProperties.Name="Done" ToolTipService.ToolTip="Done"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="White" Text="&#xE73E;"/></Button>
      </Grid>

      <Grid x:Name="AreaBar" Visibility="Collapsed" MinHeight="58">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <StackPanel Margin="14,8" VerticalAlignment="Center">
          <TextBlock x:Name="AreaName" FontSize="18" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis"/>
          <TextBlock x:Name="AreaAbout" FontSize="12" Foreground="{ThemeResource Soft}" TextWrapping="Wrap"/>
        </StackPanel>
        <Button x:Name="AreaCancel" Grid.Column="1" Style="{StaticResource Tool}" Height="58" AutomationProperties.Name="Cancel" ToolTipService.ToolTip="Cancel"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE711;"/></Button>
        <Button x:Name="AreaLoad" Grid.Column="2" Style="{StaticResource Tool}" Width="58" Height="58" Background="{ThemeResource Way}" AutomationProperties.Name="Download" ToolTipService.ToolTip="Download"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Foreground="White" Text="&#xE896;"/></Button>
      </Grid>
    </Grid>
  </Border>

  <Grid x:Name="Settings" Visibility="Collapsed" Background="{ThemeResource Ground}">
    <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
    <StackPanel Orientation="Horizontal">
)" LR"(      <Button x:Name="SettingsClose" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
      <TextBlock Text="Settings" FontSize="18" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="0,0,0,3"/>
    </StackPanel>
    <ScrollViewer Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto">
      <Grid x:Name="Columns" HorizontalAlignment="Left" Padding="0,0,0,24">
        <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <StackPanel x:Name="Column0" Margin="14,0,14,12">
        <Grid Margin="0,0,-14,0"><TextBlock Text="Offline maps" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" VerticalAlignment="Center"/>
          <Button x:Name="AreaChoose" Style="{StaticResource Tool}" HorizontalAlignment="Right" AutomationProperties.Name="Select area" ToolTipService.ToolTip="Select area"><TextBlock Style="{StaticResource Glyph}" Text="&#xE710;"/></Button></Grid>
        <StackPanel x:Name="Regions" Margin="-14,0"/>
        <TextBlock x:Name="RegionsAbout" TextWrapping="Wrap" Foreground="{ThemeResource Soft}" Margin="0,4,0,0" Visibility="Collapsed"/>
        </StackPanel>
        <StackPanel x:Name="Column1" Margin="14,0,14,12">
        <TextBlock Text="Display" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,10,0,8"/>
        <Border BorderBrush="{ThemeResource Line}" BorderThickness="1" Margin="0,1,0,8"><Grid>
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <ToggleButton x:Name="LookSystem" Style="{StaticResource Filter}" AutomationProperties.Name="System theme" ToolTipService.ToolTip="System"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE770;"/></ToggleButton>
          <ToggleButton x:Name="LookLight" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="Light theme" ToolTipService.ToolTip="Light"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE706;"/></ToggleButton>
          <ToggleButton x:Name="LookDark" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Dark theme" ToolTipService.ToolTip="Dark"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE708;"/></ToggleButton>
        </Grid></Border>
        <Grid Height="44"><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="44"/><ColumnDefinition Width="44"/><ColumnDefinition Width="44"/></Grid.ColumnDefinitions>
          <Grid Width="18" Height="18" HorizontalAlignment="Left"><Rectangle Width="12" Height="12" HorizontalAlignment="Left" VerticalAlignment="Top" Fill="{ThemeResource Soft}"/><Rectangle Width="12" Height="12" HorizontalAlignment="Right" VerticalAlignment="Bottom" Fill="{ThemeResource Soft}" Opacity="0.45"/></Grid>
          <TextBlock Text="Transparency" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,0,0"/>
          <ToggleButton x:Name="ClearNone" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="No transparency" ToolTipService.ToolTip="Off"><Grid Width="16" Height="16"><Rectangle Fill="{ThemeResource Ink}" Opacity="1"/><Rectangle Stroke="{ThemeResource Ink}" StrokeThickness="1.5"/></Grid></ToggleButton>
          <ToggleButton x:Name="ClearSome" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Some transparency" ToolTipService.ToolTip="Some"><Grid Width="16" Height="16"><Rectangle Fill="{ThemeResource Ink}" Opacity="0.45"/><Rectangle Stroke="{ThemeResource Ink}" StrokeThickness="1.5"/></Grid></ToggleButton>
          <ToggleButton x:Name="ClearMost" Grid.Column="3" Style="{StaticResource Filter}" AutomationProperties.Name="Most transparency" ToolTipService.ToolTip="Most"><Grid Width="16" Height="16"><Rectangle Fill="{ThemeResource Ink}" Opacity="0"/><Rectangle Stroke="{ThemeResource Ink}" StrokeThickness="1.5"/></Grid></ToggleButton>
        </Grid>
        <Grid Height="44">
          <Ellipse Width="16" Height="16" Fill="Black" Stroke="{ThemeResource Soft}" StrokeThickness="2" HorizontalAlignment="Left" Margin="1,0,0,0"/>
          <TextBlock Text="Pure black" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="BlackRow" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Pure black in dark mode"/>
        </Grid>
)" LR"(        <TextBlock Text="Map" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,18,0,8"/>
        <Grid Height="44"><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="44"/><ColumnDefinition Width="44"/><ColumnDefinition Width="44"/></Grid.ColumnDefinitions>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8D2;"/>
          <TextBlock Text="Text size" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,0,0"/>
          <ToggleButton x:Name="TextSmall" Grid.Column="1" Style="{StaticResource Filter}" FontSize="12" Content="A" AutomationProperties.Name="Small map text" ToolTipService.ToolTip="Small"/>
          <ToggleButton x:Name="TextNormal" Grid.Column="2" Style="{StaticResource Filter}" FontSize="16" Content="A" AutomationProperties.Name="Normal map text" ToolTipService.ToolTip="Normal"/>
          <ToggleButton x:Name="TextLarge" Grid.Column="3" Style="{StaticResource Filter}" FontSize="20" Content="A" AutomationProperties.Name="Large map text" ToolTipService.ToolTip="Large"/>
        </Grid>
        <Grid Height="44">
          <Canvas Width="18" Height="18" HorizontalAlignment="Left"><Path Data="M9,1 A8,8 0 1 1 8.99,1 Z" Stroke="{ThemeResource Soft}" StrokeThickness="1.8"/><Path Data="M9,5 A4,4 0 1 1 8.99,5 Z" Fill="{ThemeResource Soft}"/></Canvas>
          <TextBlock Text="Start at my location" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="StartHere" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Start at my location"/>
        </Grid>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8A3;"/>
          <TextBlock Text="Zoom buttons" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="ZoomRow" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Zoom buttons"/>
        </Grid>
        <TextBlock Text="Routes" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,18,0,8"/>
        <Border BorderBrush="{ThemeResource Line}" BorderThickness="1" Margin="0,0,0,8"><StackPanel>
          <Grid BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
            <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
            <ToggleButton x:Name="KeptCar" ToolTipService.ToolTip="Car" Style="{StaticResource Filter}" AutomationProperties.Name="Car"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE804;"/></ToggleButton>
            <ToggleButton x:Name="KeptBike" ToolTipService.ToolTip="Bike" Grid.Column="1" Style="{StaticResource Filter}" AutomationProperties.Name="Bike"><Canvas Width="24" Height="24"><Path Data="M5.5,11.5 A4,4 0 1 1 5.49,11.5 Z M18.5,11.5 A4,4 0 1 1 18.49,11.5 Z M5.5,15.5 L9,8.5 L16,8.5 L12,15.5 Z M8,6 L12,15.5 M6.5,6 L9.5,6 M18.5,15.5 L15,5.5 L17.5,5.5" Stroke="{ThemeResource Ink}" StrokeThickness="1.4" StrokeLineJoin="Round"/></Canvas></ToggleButton>
            <ToggleButton x:Name="KeptFoot" ToolTipService.ToolTip="Walk" Grid.Column="2" Style="{StaticResource Filter}" AutomationProperties.Name="Walk"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE805;"/></ToggleButton>
          </Grid>
          <StackPanel x:Name="KeptPanel"/>
        </StackPanel></Border>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE767;"/>
          <TextBlock Text="Voice" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="VoiceRow" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Voice"/>
        </Grid>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8EA;"/>
          <TextBlock Text="Keep screen on" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="AwakeRow" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Keep the screen on while navigating"/>
        </Grid>
        </StackPanel>
)" LR"(        <StackPanel x:Name="Column2" Margin="14,0,14,12">
        <TextBlock Text="Fuel" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,10,0,8"/>
        <Border BorderBrush="{ThemeResource Line}" BorderThickness="1"><Grid x:Name="FuelGrid">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        </Grid></Border>
        <Border x:Name="PlugBox" BorderBrush="{ThemeResource Line}" BorderThickness="1,0,1,1"><Grid x:Name="PlugGrid">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
        </Grid></Border>
        <Button x:Name="PriceRow" Style="{StaticResource Row}" Height="44" Margin="-14,0,-14,8"><Grid>
          <ContentControl Template="{StaticResource KindMoney}" Foreground="{ThemeResource Soft}" IsTabStop="False" HorizontalAlignment="Left" VerticalAlignment="Center" Margin="-3,0,0,0"/>
          <TextBlock x:Name="PriceSource" FontSize="14" VerticalAlignment="Center" Margin="30,0,36,0" TextTrimming="CharacterEllipsis"/>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Right" FontSize="14" Foreground="{ThemeResource Soft}" Text="&#xE70F;"/></Grid></Button>
        <TextBlock Text="Sources" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,18,0,8"/>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE806;"/>
          <TextBlock Text="Live departures" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="LiveTransit" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Live departures"/>
        </Grid>
        <Button x:Name="SourceRow" Style="{StaticResource Row}" Height="44" Margin="-14,0"><Grid>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8D7;"/>
          <TextBlock x:Name="Source" FontSize="14" VerticalAlignment="Center" Margin="30,0,36,0"/>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Right" FontSize="14" Foreground="{ThemeResource Soft}" Text="&#xE70F;"/></Grid></Button>
        <StackPanel x:Name="KeyOffline">
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE896;"/>
          <TextBlock Text="Offline use" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="KeyAllows" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Offline use"/>
        </Grid>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8F0;"/>
          <TextBlock Text="Navigation" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="KeyGuides" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Navigation"/>
        </Grid>
          <TextBlock TextWrapping="Wrap" Foreground="{ThemeResource Soft}" FontSize="12" Margin="30,0,0,0" Text="Requires CARTO permission"/>
        </StackPanel>
        <TextBlock Text="Diagnostics" FontSize="16" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" Margin="0,18,0,8"/>
        <Grid Height="44">
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE916;"/>
          <TextBlock Text="Frame times" FontSize="14" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="30,0,58,0"/>
          <ToggleSwitch x:Name="StatsRow" OnContent="" OffContent="" MinWidth="0" Width="44" HorizontalAlignment="Right" VerticalAlignment="Center" AutomationProperties.Name="Frame times"/>
        </Grid>
        <Button x:Name="SimulateRow" Style="{StaticResource Row}" Height="44" Margin="-14,0"><Grid>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE768;"/>
          <TextBlock Text="Simulate route" FontSize="14" VerticalAlignment="Center" Margin="30,0,36,0"/></Grid></Button>
        <Button x:Name="LogRow" Style="{StaticResource Row}" Height="44" Margin="-14,0"><Grid>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Left" Foreground="{ThemeResource Soft}" Text="&#xE8A5;"/>
          <TextBlock Text="Log" FontSize="14" VerticalAlignment="Center" Margin="30,0,36,0"/>
          <TextBlock Style="{StaticResource Glyph}" HorizontalAlignment="Right" FontSize="14" Foreground="{ThemeResource Soft}" Text="&#xE76C;"/></Grid></Button>
        <TextBlock x:Name="About" FontSize="12" Foreground="{ThemeResource Soft}" Margin="30,14,0,0"/>
        </StackPanel>
      </Grid>
    </ScrollViewer>
  </Grid>
</Grid>
</Grid>)";
