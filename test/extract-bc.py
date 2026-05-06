import os
import subprocess
import argparse
from pathlib import Path

def main():
  parser = argparse.ArgumentParser()
  parser.add_argument("project_name")
  args = parser.parse_args()

  project_dir = Path("../../llvm-test/" + args.project_name)
  bc_dir = Path("./bc/" + args.project_name)
  bc_dir.mkdir(parents=True, exist_ok=True)
  ll_dir = Path("./ll/" + args.project_name)
  ll_dir.mkdir(parents=True, exist_ok=True)

  for root, _, files in os.walk(project_dir):
    for name in files:
      path = Path(root) / name
      ext = path.suffix
            
      if (ext == 'so' or (ext == '' and os.access(path, os.X_OK))):
        bc_file = bc_dir / f"{name}.bc"
        cmd = ['get-bc', '-o', str(bc_file), str(path)]
        result = subprocess.run(cmd, capture_output=True, text=True)

        if result.returncode != 0:
          continue

        if bc_file.exists():
          ll_file = ll_dir / f"{name}.ll"
          cmd_dis = ['llvm-dis', str(bc_file), '-o', str(ll_file)]
          subprocess.run(cmd_dis, capture_output=True)

if __name__ == "__main__":
  main()