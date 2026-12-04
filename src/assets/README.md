# Application icon

Place `solution.ico` here. The native resource compiler embeds it into SolutionProgram.exe as icon resource 101, and the window class loads its large and small sizes. Windows chooses the appropriate frame for Explorer, shortcuts, taskbar and title bar.

The supplied ICO contains 16, 24, 32, 48, 64, 128 and 256 pixel RGBA frames. Original `icon-*.webp` images, including the 1024px master, may be kept in this directory. The 1024px master is not an ICO frame: the Windows ICO dimension field supports a maximum of 256 pixels.

The build automatically embeds the icon if present; otherwise it uses the default Windows application icon. No runtime image files are required.
