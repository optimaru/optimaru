# 스크립트

이 레포의 스크립트가 어디에 있고 어떻게 쓰는지. 자리는 용도로 나눈다:

| 자리 | 무엇 |
| --- | --- |
| `scripts/` | CI 나 문서 빌드가 부르는 것 (이 레포와 홈페이지 레포에서) |
| `scripts/local/` | 사람이 개발 기계에서 돌리는 도구 (CI 는 부르지 않는다) |

벤치마크 실행기는 여기 없다: 비교마다 `benchmarks/<slug>/` 아래의 `uv` 프로젝트이고 README 가 따로 있다. 아래 명령은 레포
루트에서 부른다. `tests/test_layout.py`가 `scripts/` 아래의 모든 스크립트가 여기 자기 폴더의 절에 제목을 가졌는지, 모든 제목이
있는 스크립트를 가리키는지 확인한다.

## CI 와 문서 빌드 (`scripts/`)

### `check_license_headers.py`: 엔진 헤더마다의 라이선스 머리말

`core/optimaru/` 아래의 모든 파일은 SPDX 줄과 출처 고지로 시작해야 한다(CI 의 `lint` 잡). 개수를 찍거나, 머리말이 없는
파일을 하나씩 찍고 1 로 끝난다.

```bash
python3 scripts/check_license_headers.py
```

### `check_sdist.py`: 소스 배포판에 들어가는 것

sdist 가 휠 빌드에 필요한 파일(빌드 파일, 패키지, 엔진 헤더, 유스케이스마다의 C++)을 모두 갖고 테스트는 갖지 않는지 본다.
목록은 `git ls-files`에서 오므로 `MANIFEST.in`이 빠뜨린 파일 종류는 릴리스 때가 아니라 여기서 실패한다. CI 의 `package` 잡이
자기가 만든 sdist 로 돌린다.

```bash
uvx --from build pyproject-build --sdist -o dist .
python3 scripts/check_sdist.py dist/optimaru-*.tar.gz
```

### `gen_docs_pages.py`, `llms_txt.py`, `mkdocs_hooks.py`: MkDocs 빌드의 부품

손으로 부르지 않는다: `mkdocs build` / `mkdocs serve` 때마다 `mkdocs.yml`이 불러온다.

- `gen_docs_pages.py`(mkdocs-gen-files 스크립트)는 API 레퍼런스 쪽과 내비게이션(`SUMMARY.md`)을 쓰고 `llms_txt.py`를 부른다.
- `llms_txt.py`는 사이트의 쪽 목록(`site_pages`: `docs/` 아래에 새 쪽을 만들면 여기에 한 줄 더한다)을 갖고 `llms.txt`와
  `llms-full.txt`(llmstxt.org)를 쓴다. `tests/test_llms_txt.py`가 임포트한다.
- `mkdocs_hooks.py`는 가이드의 GitHub 식 상대 링크를 사이트에 맞게 고쳐 쓴다.

```bash
uv run --no-project --with-requirements docs/requirements.txt mkdocs build --strict
uv run --no-project --with-requirements docs/requirements.txt mkdocs serve
```

### `build_versioned_docs.py`: 버전별 문서 사이트

작업 트리를 `dev`로, 0.4 이후 마이너마다 가장 새 태그를(`git archive`로) 빌드하고, 버전 메뉴의 `versions.json`을 쓰고, 가장
새 릴리스를 `latest/`로 복사하고, 예전 버전 없는 주소마다 넘겨주기를 남긴다. 릴리스 태그가 있어야 한다(`git fetch --tags`).
`docs.yml`이 결과를 올리고, 홈페이지 레포의 CI 와 배포가 엔진 체크아웃에서 이것을 돌려 `/engine-docs/`를 만든다 — 그래서 이
경로는 그 연결의 일부다.

```bash
# 올리는 빌드
uv run --no-project --with-requirements docs/requirements.txt \
    python scripts/build_versioned_docs.py --strict --out site --site-url https://optimaru.github.io/optimaru/

# dev 만 빠르게 로컬에서 보기 (한 번에 두 빌드)
uv run --no-project --with-requirements docs/requirements.txt \
    python scripts/build_versioned_docs.py --no-releases --jobs 2 --out /tmp/site --site-url http://localhost:8000/
python3 -m http.server -d /tmp/site 8000
```

옵션: `--out`(먼저 비운다), `--site-url`(`/`로 끝난다), `--strict`(`dev`에), `--jobs`(한 번에 돌리는 빌드 수),
`--no-releases`(`dev`만).

## 로컬 전용 (`scripts/local/`)

### `publish_benchmarks.py`: 벤치마크 결과를 README 와 홈페이지로

벤치마크 하네스가 결과 디렉터리에 쓴 것을 읽어, 결과가 있는 데이터 세트마다 README 의 결과 블록(`<!-- results:start -->`와
`<!-- results:end -->` 사이)을 다시 쓰고, `--homepage`를 주면 홈페이지 레포의 `src/data/benchmarks.ts`와
`src/data/benchmarkBudgets.ts`도 다시 쓴다. 디렉터리의 파일은 모두 있어도 되고 없어도 된다 — 결과가 없는 데이터 세트는 글이
그대로다. 하네스마다 쓰는 파일 이름은 스크립트의 docstring 에 있다. `tests/test_publish_benchmarks.py`가 다룬다(CI 가 그
테스트를 돌린다).

한 기계의 결과를 한 디렉터리에 둔다. `--machine` / `--machine-ko`가 그 기계의 이름이다. `--seconds`(기본 30)와
`--workers`(기본 8)는 하네스가 돈 값과 같아야 한다 — 다른 예산이나 워커 수를 적은 결과는 거부한다. `--ortools`(기본 `9.15`)는
`--workers`와 함께 홈페이지 데이터에 적는 CP-SAT 버전이다.

```bash
# 비교와 공개 세트 결과, README 만
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "Apple M4 Max Mac 한 대 (16코어)"

# 같은 것에 옆 체크아웃의 홈페이지 데이터 파일까지
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "Apple M4 Max Mac 한 대 (16코어)" \
    --homepage ../homepage

# 시간 예산 표(results/budgets/<set>.<seconds>s.json)에는 그것을 잰 엔진이 필요하다
python scripts/local/publish_benchmarks.py results/ --date 2026-12-14 \
    --machine "one Apple M4 Max Mac (16 cores)" --machine-ko "Apple M4 Max Mac 한 대 (16코어)" \
    --engine "optimaru 0.18.5" --side-by-side 10 --homepage ../homepage
```
