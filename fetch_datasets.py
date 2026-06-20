import os
import sys
import urllib.request
import zipfile
import tarfile
import xml.etree.ElementTree as ET

BASE_DIR = "test_data"

def ensure_dir(path):
    os.makedirs(path, exist_ok=True)

def download_file_with_progress(url, dest_path, display_name):
    req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
    try:
        with urllib.request.urlopen(req) as response, open(dest_path, 'wb') as out_file:
            total_length = response.getheader('Content-Length')
            
            if total_length is None:
                out_file.write(response.read())
                print(f"\rDownloaded {display_name} (Unknown size)    ")
            else:
                total_length = int(total_length)
                downloaded = 0
                chunk_size = 8192
                
                while True:
                    buffer = response.read(chunk_size)
                    if not buffer:
                        break
                    downloaded += len(buffer)
                    out_file.write(buffer)
                    
                    mb_downloaded = downloaded / (1024 * 1024)
                    mb_total = total_length / (1024 * 1024)
                    pct = (downloaded / total_length) * 100
                    
                    bar_length = 20
                    filled_length = int(bar_length * downloaded // total_length)
                    bar = '█' * filled_length + '-' * (bar_length - filled_length)
                    
                    sys.stdout.write(f"\rFetch: |{bar}| {pct:.1f}% ({mb_downloaded:.1f} MB / {mb_total:.1f} MB) Target: {display_name[:25]:<25}")
                    sys.stdout.flush()
                sys.stdout.write("\n")
    except Exception as e:
        print(f"\nFailed to download {display_name}: {e}")

def handle_archive(url, folder_name, archive_ext):
    target_dir = os.path.join(BASE_DIR, folder_name)
    ensure_dir(target_dir)
    archive_path = os.path.join(BASE_DIR, f"temp_{folder_name}{archive_ext}")
    
    download_file_with_progress(url, archive_path, f"{folder_name}{archive_ext}")
    print(f"Extracting to {target_dir}...")
    
    if archive_ext == '.zip':
        with zipfile.ZipFile(archive_path, 'r') as zip_ref:
            zip_ref.extractall(target_dir)
    elif archive_ext == '.tar.gz':
        with tarfile.open(archive_path, 'r:gz') as tar_ref:
            tar_ref.extractall(target_dir)
            
    os.remove(archive_path)

def fetch_arxiv_pdfs(count=50):
    pdf_dir = os.path.join(BASE_DIR, 'pdfs')
    ensure_dir(pdf_dir)
    
    print(f"\nQuerying ArXiv API for {count} PDFs...")
    url = f"http://export.arxiv.org/api/query?search_query=cat:cs.DS&start=0&max_results={count}"
    
    try:
        response = urllib.request.urlopen(url).read()
        root = ET.fromstring(response)
        
        for entry in root.findall('{http://www.w3.org/2005/Atom}entry'):
            for link in entry.findall('{http://www.w3.org/2005/Atom}link'):
                if link.attrib.get('title') == 'pdf':
                    pdf_url = link.attrib['href'] + '.pdf'
                    pdf_id = pdf_url.split('/')[-1]
                    dest = os.path.join(pdf_dir, pdf_id)
                    
                    if not os.path.exists(dest):
                        download_file_with_progress(pdf_url, dest, pdf_id)
                    break
    except Exception as e:
        print(f"ArXiv query failed: {e}")

def fetch_sample_videos():
    vid_dir = os.path.join(BASE_DIR, 'videos')
    ensure_dir(vid_dir)

    urls = [
        "https://raw.githubusercontent.com/mediaelement/mediaelement-files/master/big_buck_bunny.mp4",
        "https://github.com/intel-iot-devkit/sample-videos/raw/master/car-detection.mp4",
        "https://github.com/intel-iot-devkit/sample-videos/raw/master/person-bicycle-car-detection.mp4"
    ]
    
    print("\nFetching Video Samples...")
    for i, url in enumerate(urls):
        vid_name = f"video_{i}.mp4"
        dest = os.path.join(vid_dir, vid_name)
        if not os.path.exists(dest):
            download_file_with_progress(url, dest, vid_name)

if __name__ == "__main__":
    ensure_dir(BASE_DIR)
    
    print("Fetching Silesia Corpus (Databases, Binaries, Source Code)...")
    handle_archive("https://sun.aei.polsl.pl//~sdeor/corpus/silesia.zip", "silesia", ".zip")
    
    print("\nFetching Canterbury Corpus (Standard Text Benchmark)...")
    handle_archive("http://corpus.canterbury.ac.nz/resources/cantrbry.tar.gz", "canterbury", ".tar.gz")
    
    fetch_arxiv_pdfs(count=50)
    fetch_sample_videos()
    
    print("\nDataset generation complete. Please add your local images to test_data/images, then run benchmark.py.")