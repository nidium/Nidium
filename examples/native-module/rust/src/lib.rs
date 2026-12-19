//! The functions of Rust the module calls : `extern "C"`, with their name kept.

/// How many words `text` has (UTF-8, `length` bytes).
///
/// # Safety
/// `text` points to `length` bytes, which stay valid for the call.
#[no_mangle]
pub unsafe extern "C" fn greeter_words(text: *const u8, length: usize) -> u32 {
    if text.is_null() {
        return 0;
    }

    let bytes = std::slice::from_raw_parts(text, length);

    match std::str::from_utf8(bytes) {
        Ok(text) => text.split_whitespace().count() as u32,
        Err(_) => 0,
    }
}
