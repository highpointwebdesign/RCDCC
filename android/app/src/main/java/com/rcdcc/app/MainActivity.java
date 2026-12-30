package com.rcdcc.app;

import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.graphics.Color;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.WebView;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
import androidx.activity.EdgeToEdge;
import com.getcapacitor.BridgeActivity;
import com.getcapacitor.WebViewListener;

public class MainActivity extends BridgeActivity {
    private int notificationTopInset;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Phones stay portrait; tablets are allowed to rotate.
        if (isTabletDevice()) {
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR);
        } else {
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
        }

        // Modern edge-to-edge (replaces FLAG_LAYOUT_NO_LIMITS)
        EdgeToEdge.enable(this);

        WindowInsetsControllerCompat insetsController =
            new WindowInsetsControllerCompat(getWindow(), getWindow().getDecorView());
        insetsController.show(WindowInsetsCompat.Type.navigationBars());
        insetsController.setAppearanceLightNavigationBars(false);

        WebView webView = getBridge().getWebView();
        ((View) webView.getParent()).setBackgroundColor(Color.BLACK);
        getBridge().addWebViewListener(new WebViewListener() {
            @Override
            public void onPageLoaded(WebView loadedWebView) {
                applyNotificationTopInset(loadedWebView);
            }
        });
        ViewCompat.setOnApplyWindowInsetsListener(webView, (view, insets) -> {
            int bottom = insets.getInsets(WindowInsetsCompat.Type.navigationBars()).bottom;
            notificationTopInset = insets.getInsets(
                WindowInsetsCompat.Type.statusBars() | WindowInsetsCompat.Type.displayCutout()
            ).top;
            applyNotificationTopInset(webView);
            ViewGroup.MarginLayoutParams params = (ViewGroup.MarginLayoutParams) view.getLayoutParams();
            if (params.bottomMargin != bottom) {
                params.bottomMargin = bottom;
                view.setLayoutParams(params);
            }
            return insets;
        });
        ViewCompat.requestApplyInsets(webView);
    }

    private void applyNotificationTopInset(WebView webView) {
        float insetDp = notificationTopInset / getResources().getDisplayMetrics().density;
        webView.evaluateJavascript(
            "if (document.documentElement) document.documentElement.style.setProperty('--notification-safe-area-top', '"
                + insetDp + "px')",
            null
        );
    }

    private boolean isTabletDevice() {
        Configuration config = getResources().getConfiguration();
        return config.smallestScreenWidthDp >= 600;
    }
}