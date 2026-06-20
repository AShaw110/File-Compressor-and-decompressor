import os
import sys
import subprocess
import filecmp

EXECUTABLE = "./main.exe"
TEST_DIR = "./test_data"

def verify_decompression():
    if not os.path.exists(TEST_DIR):
        print(f"Error: Directory {TEST_DIR} not found.")
        return

    files_to_test = []
    for root, _, files in os.walk(TEST_DIR):
        for file in files:
            filepath = os.path.join(root, file)
            ext = os.path.splitext(file)[1].lower()
            if os.path.getsize(filepath) > 0 and ext not in ['.bin', '.decompressed']:
                files_to_test.append(filepath)

    total_files = len(files_to_test)
    if total_files == 0:
        print("No files to verify.")
        return

    print(f"Beginning byte-for-byte verification on {total_files} files...\n")
    failures = []

    for index, filepath in enumerate(files_to_test, start=1):
        filename = os.path.basename(filepath)
        
        pct_complete = (index / total_files) * 100
        bar_length = 20
        filled_length = int(bar_length * index // total_files)
        bar = '█' * filled_length + '-' * (bar_length - filled_length)
        
        sys.stdout.write(f"\rVerify: |{bar}| {pct_complete:.1f}% ({index}/{total_files}) Checking: {filename[:25]:<25}")
        sys.stdout.flush()

        comp_process = subprocess.run([EXECUTABLE, "compress", filepath], capture_output=True)
        bin_file = filepath + ".bin"

        if comp_process.returncode != 0 or not os.path.exists(bin_file):
            failures.append((filename, "Compression crash or missing output"))
            continue

        decomp_process = subprocess.run([EXECUTABLE, "decompress", bin_file], capture_output=True)
        decomp_file = bin_file + ".decompressed"

        if decomp_process.returncode != 0 or not os.path.exists(decomp_file):
            failures.append((filename, "Decompression crash or missing output"))
            if os.path.exists(bin_file): os.remove(bin_file)
            continue

        is_match = filecmp.cmp(filepath, decomp_file, shallow=False)
        
        if not is_match:
            failures.append((filename, "DATA CORRUPTION: Byte mismatch detected"))

        os.remove(bin_file)
        os.remove(decomp_file)

    sys.stdout.write("\r" + " " * 80 + "\r")
    sys.stdout.flush()

    print(f"{'='*60}")
    print(f"VERIFICATION REPORT")
    print(f"{'='*60}")
    
    if not failures:
        print(f"SUCCESS: 100% Data Integrity. All {total_files} files match perfectly.")
    else:
        print(f"CRITICAL FAILURE: {len(failures)} files corrupted or failed during processing.")
        for name, reason in failures:
            print(f"  -> {name}: {reason}")

if __name__ == "__main__":
    verify_decompression()