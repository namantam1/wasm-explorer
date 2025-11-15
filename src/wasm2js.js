import createWasm2JSModule from "./wasm/wasm2js-web";

let Module = null;
let currentFormat = 'wat';

// Initialize Emscripten module
createWasm2JSModule({
    onRuntimeInitialized: function () {
        updateStatus('✅ Wasm2JS module loaded and ready!');
        document.getElementById('convertBtn').disabled = false;
    },
    print: function (text) {
        console.log(text);
    },
    printErr: function (text) {
        console.error(text);
    }
}).then(function (instance) {
    Module = instance;
});

// Format selector
document.querySelectorAll('input[name="format"]').forEach(radio => {
    radio.addEventListener('change', (e) => {
        currentFormat = e.target.value;
        const input = document.getElementById('input');
        if (currentFormat === 'wasm') {
            input.placeholder = 'Load a .wasm file using the "Load File" button...';
            input.disabled = true;
            input.value = '[Binary WASM file loaded - use "Load File" button]';
        } else {
            input.placeholder = 'Enter WebAssembly Text format (WAT)...';
            input.disabled = false;
            if (input.value === '[Binary WASM file loaded - use "Load File" button]') {
                input.value = '';
            }
        }
    });
});

// File upload
const fileInput = document.getElementById('fileInput');
fileInput.addEventListener('change', async (e) => {
    const file = e.target.files[0];
    if (!file) return;

    const fileName = file.name.toLowerCase();
    const input = document.getElementById('input');

    try {
        if (fileName.endsWith('.wasm')) {
            const arrayBuffer = await file.arrayBuffer();
            const uint8Array = new Uint8Array(arrayBuffer);
            // Store binary data for conversion
            window.wasmBinaryData = uint8Array;
            input.value = `[Binary WASM file loaded: ${file.name}]`;
            document.querySelector('input[value="wasm"]').checked = true;
            currentFormat = 'wasm';
            input.disabled = true;
            updateStatus(`✅ Loaded ${file.name} (${uint8Array.length} bytes)`);
        } else if (fileName.endsWith('.wat')) {
            const text = await file.text();
            input.value = text;
            window.wasmBinaryData = null;
            document.querySelector('input[value="wat"]').checked = true;
            currentFormat = 'wat';
            input.disabled = false;
            updateStatus(`✅ Loaded ${file.name}`);
        }
    } catch (err) {
        updateStatus(`❌ Error loading file: ${err.message}`);
    }
    // Reset file input so same file can be loaded again
    fileInput.value = '';
});

// Convert button
document.getElementById('convertBtn').addEventListener('click', () => {
    if (!Module || !Module.convertWasmToJSFromBytes) {
        updateStatus('❌ Module not loaded yet. Please wait...');
        return;
    }

    const input = document.getElementById('input');
    const output = document.getElementById('output');
    const optimizeLevel = parseInt(document.getElementById('optimizeLevel').value);
    const loading = document.getElementById('loading');

    loading.classList.add('active');
    document.getElementById('convertBtn').disabled = true;

    // Use setTimeout to allow UI to update
    setTimeout(() => {
        try {
            let result;

            if (currentFormat === 'wasm' && window.wasmBinaryData) {
                // Pass Uint8Array directly to C++ - no string conversion
                result = Module.convertWasmToJSFromBytes(window.wasmBinaryData, optimizeLevel);
            } else {
                const watText = input.value.trim();
                if (!watText || watText.startsWith('[Binary WASM file loaded')) {
                    throw new Error('Please enter WAT text or load a WASM file');
                }
                result = Module.convertWatToJS(watText, optimizeLevel);
            }

            if (result.startsWith('Error:') || result.startsWith('Parse Error:')) {
                output.innerHTML = `<span class="error">${escapeHtml(result)}</span>`;
                updateStatus('❌ Conversion failed. See output for details.');
            } else {
                output.textContent = result;
                updateStatus('✅ Conversion successful!');
            }
        } catch (err) {
            output.innerHTML = `<span class="error">Error: ${escapeHtml(err.message)}</span>`;
            updateStatus(`❌ Error: ${err.message}`);
        } finally {
            loading.classList.remove('active');
            document.getElementById('convertBtn').disabled = false;
        }
    }, 100);
});

// Copy button
document.getElementById('copyBtn').addEventListener('click', async () => {
    const output = document.getElementById('output');
    try {
        await navigator.clipboard.writeText(output.textContent);
        const btn = document.getElementById('copyBtn');
        const originalText = btn.textContent;
        btn.textContent = '✅ Copied!';
        setTimeout(() => {
            btn.textContent = originalText;
        }, 2000);
    } catch (err) {
        updateStatus('❌ Failed to copy to clipboard');
    }
});

function updateStatus(message) {
    document.getElementById('status').textContent = message;
}

function escapeHtml(text) {
    const div = document.createElement('div');
    div.textContent = text;
    return div.innerHTML;
}

// Initial state
document.getElementById('convertBtn').disabled = true;
updateStatus('⏳ Loading wasm2js module...');
