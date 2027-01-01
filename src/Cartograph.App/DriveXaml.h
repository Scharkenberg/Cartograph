// The look of the navigation, a part of ChromeXaml.h: the sign, and the bar that stands in the sheet.
// The sign has the colors of the road that it leads to, as on real ones. Its own theme gives all in it the right ink.
LR"(
  <Grid x:Name="DriveSign" Visibility="Collapsed" VerticalAlignment="Top">
    <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
    <Border x:Name="DriveGround" BorderBrush="{ThemeResource Ink}">
      <Button x:Name="DriveRepeat" Style="{StaticResource Flat}" AutomationProperties.Name="Say it again"><Grid MinHeight="112">
        <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
        <Viewbox x:Name="DriveIconBox" Width="88" Height="88" Margin="12,10,12,10"><ContentControl x:Name="DriveIcon" IsTabStop="False"/></Viewbox>
        <ProgressRing x:Name="DriveBusy" Width="56" Height="56" Foreground="{ThemeResource Ink}"/>
        <StackPanel Grid.Column="1" VerticalAlignment="Center" Margin="0,0,8,10">
          <StackPanel x:Name="DriveFar" Orientation="Horizontal" Height="56">
            <TextBlock x:Name="DriveMeters" FontSize="48" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextLineBounds="TrimToBaseline" VerticalAlignment="Bottom" Margin="0,0,0,8"/>
            <TextBlock x:Name="DriveUnit" FontSize="24" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextLineBounds="TrimToBaseline" VerticalAlignment="Bottom" Margin="6,0,0,8"/>
          </StackPanel>
          <Grid>
            <Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
            <StackPanel x:Name="DriveShields" Orientation="Horizontal"/>
            <TextBlock x:Name="DriveRoad" Grid.Column="1" FontSize="22" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" MaxLines="2" TextTrimming="CharacterEllipsis"/>
          </Grid>
          <TextBlock x:Name="DriveToward" FontSize="18" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis" MaxLines="1"/>
        </StackPanel>
        <StackPanel x:Name="DriveBeacons" Grid.Column="2" VerticalAlignment="Center" Margin="0,0,16,0">
          <Path x:Name="Beacon3" Data="M0,16 L22,4 L22,14 L0,26 Z" Fill="{ThemeResource Ink}"/>
          <Path x:Name="Beacon2" Data="M0,16 L22,4 L22,14 L0,26 Z" Fill="{ThemeResource Ink}"/>
          <Path x:Name="Beacon1" Data="M0,16 L22,4 L22,14 L0,26 Z" Fill="{ThemeResource Ink}"/>
        </StackPanel>
      </Grid></Button>
    </Border>
    <Border x:Name="DriveThen" Grid.Row="1" HorizontalAlignment="Left" BorderBrush="{ThemeResource Ink}"><StackPanel Orientation="Horizontal" Margin="20,4,16,8">
      <TextBlock Style="{StaticResource Glyph}" FontSize="14" Foreground="{ThemeResource Ink}" Margin="0,0,10,0" Text="&#xE76C;"/>
      <Viewbox Width="36" Height="36"><ContentControl x:Name="DriveThenIcon" IsTabStop="False"/></Viewbox>
    </StackPanel></Border>
    <Border x:Name="DriveNote" Grid.Row="1" HorizontalAlignment="Right" VerticalAlignment="Top" Background="#FFB000"><StackPanel Orientation="Horizontal" Margin="12,8,16,8">
      <TextBlock x:Name="DriveNoteSign" Style="{StaticResource Glyph}" FontSize="18" Foreground="#23272C" Margin="0,0,10,0"/>
      <TextBlock x:Name="DriveNoteText" FontSize="18" FontWeight="SemiBold" Foreground="#23272C"/>
    </StackPanel></Border>
  </Grid>
)"
