import os
import sys
import time
import zlib
import subprocess
import statistics
from collections import defaultdict

EXECUTABLE = "./main.exe"
TEST_DIR = "./test_data"

def format_time(t): return f"{t:.4f}s"
def format_ratio(r): return f"{r:.2f}%"

def benchmark():
    results = defaultdict(lambda: {'zlib_times': [], 'zlib_pct': [], 'cpp_times': [], 'cpp_pct': []})

    if not os.path.exists(TEST_DIR):
        print(f"Error: Directory {TEST_DIR} not found. Run fetch_datasets.py first.")
        return

    all_valid_files = []
    total_bytes = 0

    for root, _, files in os.walk(TEST_DIR):
        for file in files:
            filepath = os.path.join(root, file)
            ext = os.path.splitext(file)[1].lower()
            size = os.path.getsize(filepath)
            
            if size > 0 and ext not in ['.bin', '.decompressed']:
                all_valid_files.append((filepath, ext))
                total_bytes += size

    total_files = len(all_valid_files)
    if total_files == 0:
        print("No valid files found to benchmark.")
        return

    total_mb = total_bytes / (1024 * 1024)
    print(f"Beginning benchmark on {total_files} files (Total size: {total_mb:.1f} MB)...\n")
    
    processed_bytes = 0

    for filepath, ext in all_valid_files:
        original_size = os.path.getsize(filepath)
        filename = os.path.basename(filepath)
        processed_bytes += original_size
        
        current_mb = processed_bytes / (1024 * 1024)
        pct_complete = (processed_bytes / total_bytes) * 100
        
        bar_length = 20
        filled_length = int(bar_length * processed_bytes // total_bytes)
        bar = '█' * filled_length + '-' * (bar_length - filled_length)
        
        sys.stdout.write(f"\rProcess: |{bar}| {pct_complete:.1f}% ({current_mb:.1f} MB / {total_mb:.1f} MB) Target: {filename[:25]:<25}")
        sys.stdout.flush()

        with open(filepath, 'rb') as f:
            data = f.read()

        # ZLIB Pass
        start_zlib = time.perf_counter()
        zlib_compressed = zlib.compress(data, level=6)
        end_zlib = time.perf_counter()

        zlib_size = len(zlib_compressed)
        zlib_pct = ((original_size - zlib_size) / original_size) * 100
        results[ext]['zlib_times'].append(end_zlib - start_zlib)
        results[ext]['zlib_pct'].append(zlib_pct)

        # Custom C++ Pass
        start_cpp = time.perf_counter()
        sub = subprocess.run([EXECUTABLE, "compress", filepath], capture_output=True)
        end_cpp = time.perf_counter()

        if sub.returncode != 0:
            print(f"\nFAILED: {filepath} - Executable returned error code {sub.returncode}")
            continue

        cpp_compressed_file = filepath + ".bin"
        if os.path.exists(cpp_compressed_file):
            cpp_size = os.path.getsize(cpp_compressed_file)
            cpp_pct = ((original_size - cpp_size) / original_size) * 100
            
            results[ext]['cpp_times'].append(end_cpp - start_cpp)
            results[ext]['cpp_pct'].append(cpp_pct)
            os.remove(cpp_compressed_file)

    # Clear progress bar
    sys.stdout.write("\r" + " " * 100 + "\r")
    sys.stdout.flush()

    print(f"{'='*60}")
    print(f"BENCHMARK REPORT (Processed {total_files} files | {total_mb:.1f} MB)")
    print(f"{'='*60}")

    for ext, data in sorted(results.items()):
        count = len(data['cpp_times'])
        if count == 0:
            continue
            
        print(f"\n[ File Type: {ext.upper() if ext else 'UNKNOWN'} | Count: {count} ]")
        
        zt_mean = statistics.mean(data['zlib_times'])
        zt_med = statistics.median(data['zlib_times'])
        zr_mean = statistics.mean(data['zlib_pct'])
        zr_med = statistics.median(data['zlib_pct'])
        
        ct_mean = statistics.mean(data['cpp_times'])
        ct_med = statistics.median(data['cpp_times'])
        cr_mean = statistics.mean(data['cpp_pct'])
        cr_med = statistics.median(data['cpp_pct'])

        print(f"  Standard ZLIB:")
        print(f"    Speed:        Mean = {format_time(zt_mean):<10} | Median = {format_time(zt_med)}")
        print(f"    Space Saved:  Mean = {format_ratio(zr_mean):<10} | Median = {format_ratio(zr_med)}")
        print(f"  Custom C++:")
        print(f"    Speed:        Mean = {format_time(ct_mean):<10} | Median = {format_time(ct_med)}")
        print(f"    Space Saved:  Mean = {format_ratio(cr_mean):<10} | Median = {format_ratio(cr_med)}")

if __name__ == "__main__":
    benchmark()