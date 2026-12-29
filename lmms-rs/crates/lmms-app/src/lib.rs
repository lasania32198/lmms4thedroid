//! LMMS (Rust) Android entry point.

mod audio;
mod ui;

#[cfg(target_os = "android")]
use gpui::{prelude::*, App, Application, WindowOptions};

#[cfg(target_os = "android")]
use gpui_mobile::android::jni;

#[cfg(target_os = "android")]
#[no_mangle]
fn android_main(app: android_activity::AndroidApp) {
    android_logger::init_once(
        android_logger::Config::default().with_max_level(log::LevelFilter::Info).with_tag("LMMS"),
    );
    jni::install_panic_hook();
    log::info!("android_main: entered");

    // Ask wgpu for OpenGL ES. gpui-mobile stores a preferred backend but the
    // wgpu instance is created inside gpui's renderer, so also set the wgpu
    // environment override; if the renderer ignores it, Vulkan is used.
    std::env::set_var("WGPU_BACKEND", "gl");

    let platform = jni::init_platform(&app);
    platform.set_preferred_backend(gpui_mobile::android::AndroidBackend::Gles);
    let Some(shared) = jni::shared_platform() else {
        log::error!("shared_platform() returned None");
        return;
    };

    Application::with_platform(shared.into_rc()).run(|cx: &mut App| {
        let open = cx.open_window(WindowOptions { window_bounds: None, ..Default::default() }, |_window, cx| {
            cx.new(|_| ui::MainView::new())
        });
        cx.spawn(async move |_cx| {
            if let Err(e) = open.await {
                log::error!("open_window failed: {e:#}");
            }
        })
        .detach();
        cx.activate(true);
    });
}
