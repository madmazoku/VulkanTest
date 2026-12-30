package org.vulkantest.app;
import android.hardware.display.DeviceProductInfo;
import android.os.Build;
import android.view.Display;
import org.libsdl.app.SDLActivity;
public class MainActivity extends SDLActivity
{
    @Override protected String[] getLibraries()
    {
        return new String[] {"SDL3", "main"};
    }
    // Called by the SDL game thread. The Activity's assigned display follows window moves.
    // Return 0 for unknown, 1 for the device panel, 2 for an external output.
    public int boardDisplayLocation()
    {
        Display display = Build.VERSION.SDK_INT >= 30 ? getDisplay() : getWindowManager().getDefaultDisplay();
        if (display == null || !display.isValid())
            return 0;
        if (Build.VERSION.SDK_INT >= 36 && Build.VERSION.SDK_INT_FULL >= Build.VERSION_CODES_FULL.BAKLAVA_1)
            return display.isInternal() ? 1 : 2;
        if (Build.VERSION.SDK_INT >= 31)
        {
            DeviceProductInfo product = display.getDeviceProductInfo();
            if (product != null)
            {
                switch (product.getConnectionToSinkType())
                {
                case DeviceProductInfo.CONNECTION_TO_SINK_BUILT_IN:
                    return 1;
                case DeviceProductInfo.CONNECTION_TO_SINK_DIRECT:
                case DeviceProductInfo.CONNECTION_TO_SINK_TRANSITIVE:
                    return 2;
                }
            }
        }
        return 0;
    }

    @Override protected String[] getArguments()
    {
        if (getIntent().getBooleanExtra("preview_sky", false))
            return new String[] {"--preview-sky"};
        if (getIntent().getBooleanExtra("profile_budget", false))
            return new String[] {"--profile-budget"};
        if (getIntent().getBooleanExtra("preview_markers", false))
            return new String[] {"--preview-markers"};
        return getIntent().getBooleanExtra("smoke", false) ? new String[] {"--smoke"} : new String[0];
    }
}
