package org.vulkantest.app;
import org.libsdl.app.SDLActivity;
public class MainActivity extends SDLActivity
{
    @Override protected String[] getLibraries()
    {
        return new String[] {"SDL3", "main"};
    }
    @Override protected String[] getArguments()
    {
        return getIntent().getBooleanExtra("smoke", false) ? new String[] {"--smoke"} : new String[0];
    }
}
