# メモリアロケータの自作

## 使用技術
- C23
- Clang
- [cuno](https://github.com/itsakeyfut/cuno)

## Cuno の改善点

### ワークスペース（複数パッケージ）にしたい

c-from-scratch では vector、alloc（自作アロケータ）……と、パッケージを増やしていく予定。
alloc を vector から使うことは、path 依存でできる。

```toml
[dependencies]
alloc = { path = "../alloc" }
```

ただし、現状の cuno にはワークスペースがないので、次のような手間がかかる。

- パッケージごとに cd して `cuno test` / `cuno lint` を実行する必要がある
- edition・compiler・warnings・lint の allow など、全パッケージ共通の設定を、各 Cuno.toml にコピーすることになる
- `target/` がパッケージごとに作られる

ワークスペースはロードマップに載っているが、書き方（project-layout.md）はまだ未定になっている。

expected:

Cargo のように、ルートの Cuno.toml で共通設定をまとめ、各パッケージはそれを継承したい。

```toml
# c-from-scratch/Cuno.toml
[workspace]
members = ["projects/vector", "projects/alloc"]

[workspace.package]
lang = "c"
edition = "c23"

[workspace.toolchain]
compiler = "clang"

[workspace.build]
warnings = "pedantic"
warnings-as-errors = true

[workspace.lint]
allow = ["clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling"]
```

```toml
# c-from-scratch/projects/vector/Cuno.toml
[package]
name = "vector"
version = "0.1.0"
lang.workspace = true
edition.workspace = true

[dependencies]
alloc = { workspace = true }
```

```
$ cuno test              # ワークスペース全体
$ cuno test -p vector    # vector だけ
```

### cuno test でサニタイザ（ASan / UBSan）を使いたい

Vector を作っている途中、次のようなメモリのバグを経験した。

- memcpy の領域の重なり（insert で memmove の代わりに memcpy を使った）
- 自分自身の要素を push したときの use-after-free（拡張で古い領域が解放される）

こうしたバグは、値がおかしくなるかクラッシュするだけで、原因の場所が分からない。
実際、上の出力でも `insert_into_empty_vector` は exit code 0xC0000005（アクセス違反）としか表示されない。

ASan が有効なら、バグの種類と発生した行が分かる。

```
ERROR: AddressSanitizer: memcpy-param-overlap: memory ranges [...) and [...) overlap
    #1 in vector_insert src/vector.c:...
```

testing.md には `cuno test --sanitize address` が仕様として書かれているが、まだ実装されていない（ロードマップでは後回し）。
自分でフラグを渡そうとすると、Windows では ASan のランタイム（`clang_rt.asan_dynamic-x86_64.dll`）を PATH に置くなどの手間がかかる。

また、自作アロケータでは 1 つの大きな領域を切り分けて使うので、ASan はその中でのはみ出しを検出できない。
`ASAN_POISON_MEMORY_REGION` で使用禁止の範囲を手動で ASan に伝える必要がある。
この処理を入れるかどうかは `__has_feature(address_sanitizer)` で判定するので、cuno がサニタイザのフラグを正しく渡してくれれば、アロケータ側のコードだけで対応できる。

expected:

```
$ cuno test --sanitize address,undefined
```

毎回指定しなくて済むように、Cuno.toml にも書けると嬉しい。

```toml
[profile.dev]
sanitize = ["address", "undefined"]
```