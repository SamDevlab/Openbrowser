use html5ever::{parse_document, tendril::TendrilSink};
use markup5ever_rcdom::{Handle, NodeData, RcDom};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::slice;
use std::str;

type Append = unsafe extern "C" fn(
    *mut std::ffi::c_void, usize, u8, *const u8, usize, *const u8, usize,
) -> usize;
type Attribute = unsafe extern "C" fn(
    *mut std::ffi::c_void, usize, *const u8, usize, *const u8, usize,
) -> bool;

/// Probe-only ABI. The caller owns the output and copies each byte before
/// returning. usize::MAX signals callback failure.
///
/// # Safety
/// `input` must point to `len` readable bytes and `context` must remain valid
/// for both callbacks throughout the call. Callbacks must not unwind or retain
/// pointers into Rust-owned data.
#[no_mangle]
pub unsafe extern "C" fn ob_html5ever_probe(
    input: *const u8, len: usize, context: *mut std::ffi::c_void,
    append: Append, attribute: Attribute,
) -> bool {
    if input.is_null() || len > 1024 * 1024 || context.is_null() { return false; }
    catch_unwind(AssertUnwindSafe(|| {
        let bytes = slice::from_raw_parts(input, len);
        let Ok(html) = str::from_utf8(bytes) else { return false; };
        let dom = parse_document(RcDom::default(), Default::default()).one(html);
        let mut stack: Vec<(Handle, usize, usize)> = Vec::new();
        for child in dom.document.children.borrow().iter().rev() {
            stack.push((child.clone(), 0, 1));
        }
        let mut count = 1usize;
        while let Some((node, parent, depth)) = stack.pop() {
            if depth > 128 { return false; }
            let (kind, name, text) = match &node.data {
                NodeData::Element { name, .. } => (0u8, name.local.to_string(), String::new()),
                NodeData::Text { contents } => (1u8, "#text".to_owned(), contents.borrow().to_string()),
                _ => continue,
            };
            if count >= 16384 { return false; }
            let index = append(context, parent, kind, name.as_ptr(), name.len(), text.as_ptr(), text.len());
            if index == usize::MAX { return false; }
            count += 1;
            if let NodeData::Element { attrs, .. } = &node.data {
                let attrs = attrs.borrow();
                if attrs.len() > 64 { return false; }
                for attr in attrs.iter() {
                    let key = attr.name.local.as_ref();
                    let value = attr.value.as_ref();
                    if key.len() + value.len() > 8192 ||
                        !attribute(context, index, key.as_ptr(), key.len(), value.as_ptr(), value.len()) {
                        return false;
                    }
                }
            }
            for child in node.children.borrow().iter().rev() {
                stack.push((child.clone(), index, depth + 1));
            }
        }
        true
    })).unwrap_or(false)
}
