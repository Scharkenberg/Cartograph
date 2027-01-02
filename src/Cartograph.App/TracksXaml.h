// The look of the tracks, a part of ChromeXaml.h.
LR"(
      <Grid x:Name="TracksBar" Visibility="Collapsed">
        <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition/><RowDefinition Height="Auto"/></Grid.RowDefinitions>
        <Grid Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,0,0,1">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
          <StackPanel VerticalAlignment="Center" Margin="14,0,0,0"><TextBlock x:Name="TrackName" FontSize="15" FontWeight="SemiBold" Foreground="{ThemeResource Ink}" TextTrimming="CharacterEllipsis"/>
            <TextBlock x:Name="TrackAbout" FontSize="12" Foreground="{ThemeResource Soft}" TextTrimming="CharacterEllipsis"/></StackPanel>
          <Button x:Name="TrackOpen" Grid.Column="1" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="Open file" ToolTipService.ToolTip="Open file"><TextBlock Style="{StaticResource Glyph}" Text="&#xE8E5;"/></Button>
          <Button x:Name="TrackFold" Grid.Column="2" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="Details" ToolTipService.ToolTip="Details"><TextBlock x:Name="TrackFoldSign" Style="{StaticResource Glyph}" Text="&#xE70D;"/></Button>
          <Button x:Name="TrackClose" Grid.Column="3" Style="{StaticResource Tool}" Height="50" AutomationProperties.Name="Close" ToolTipService.ToolTip="Close"><TextBlock Style="{StaticResource Glyph}" Text="&#xE711;"/></Button>
        </Grid>
        <ScrollViewer x:Name="TrackScroll" Grid.Row="1" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto"><StackPanel x:Name="TrackList"/></ScrollViewer>
        <StackPanel x:Name="TrackFacts" Grid.Row="1" Margin="14,12">
          <Grid><Grid.ColumnDefinitions><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/><ColumnDefinition/></Grid.ColumnDefinitions>
            <TextBlock x:Name="TrackLength" FontSize="22" FontWeight="SemiBold" Foreground="{ThemeResource Ink}"/>
            <TextBlock x:Name="TrackTime" Grid.Column="1" FontSize="22" Foreground="{ThemeResource Ink}" Margin="20,0,0,0"/>
            <TextBlock x:Name="TrackClimb" Grid.Column="2" FontSize="14" Foreground="{ThemeResource Soft}" HorizontalAlignment="Right" VerticalAlignment="Bottom" Margin="0,0,0,3"/>
          </Grid>
          <Grid>
            <Polygon x:Name="TrackHeights" Height="44" Margin="0,8,0,0" Stretch="Fill" Fill="{ThemeResource Accent}" Opacity="0.5"/>
            <Grid x:Name="TrackHere" Margin="0,8,0,0"><Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
              <Rectangle Grid.Column="1" Width="2" HorizontalAlignment="Left" Fill="{ThemeResource Ink}"/></Grid>
          </Grid>
        </StackPanel>
        <Button x:Name="TrackRecord" Grid.Row="2" Style="{StaticResource Action}" Height="46" Background="{ThemeResource Way}" AutomationProperties.Name="Record" ToolTipService.ToolTip="Record"><Ellipse Width="18" Height="18" Fill="White"/></Button>
        <Grid x:Name="TrackRunning" Grid.Row="2" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="TrackPause" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Pause"><TextBlock x:Name="TrackPauseSign" Style="{StaticResource Glyph}" FontSize="20" Text="&#xE769;"/></Button>
          <Button x:Name="TrackStop" Grid.Column="1" Style="{StaticResource Action}" Height="46" Background="{ThemeResource Way}" AutomationProperties.Name="Stop" ToolTipService.ToolTip="Stop"><Rectangle Width="16" Height="16" Fill="White"/></Button>
        </Grid>
        <Grid x:Name="TrackActions" Grid.Row="2" Background="{ThemeResource Raised}" BorderBrush="{ThemeResource Line}" BorderThickness="0,1,0,0">
          <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>
          <Button x:Name="TrackShare" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Share" ToolTipService.ToolTip="Share"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE72D;"/></Button>
          <Button x:Name="TrackSave" Grid.Column="1" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Save file" ToolTipService.ToolTip="Save file"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE74E;"/></Button>
          <Button x:Name="TrackDelete" Grid.Column="2" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Delete" ToolTipService.ToolTip="Delete"><TextBlock Style="{StaticResource Glyph}" FontSize="20" Text="&#xE74D;"/></Button>
          <Button x:Name="TrackKeep" Grid.Column="3" Style="{StaticResource Action}" Height="46" AutomationProperties.Name="Save places" ToolTipService.ToolTip="Save places"><TextBlock x:Name="TrackKeepSign" Style="{StaticResource Glyph}" FontSize="20" Text="&#xE734;"/></Button>
        </Grid>
      </Grid>
)"
