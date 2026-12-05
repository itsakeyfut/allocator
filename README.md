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

### 異常終了を期待するテスト（death test）を書きたい

アロケータでは、呼び出し側のバグ（契約違反）を `assert` で検出している。

- Stack Allocator：最後に確保したブロック以外を解放したら止まる
- Arena：現在位置より先の mark へ rewind したら止まる
- 共通：アラインメントに 2 の累乗以外を渡したら止まる

しかし、cuno には「このテストはプロセスが異常終了すれば成功」と書く仕組みがない。
結果を報告せずに終了したテストは失敗として扱われるので、`assert` が正しく働くことをテストできない。

```c
cuno_test("free out of order aborts") {
    alignas(16) unsigned char buf[128];
    StackAllocator stack;
    stack_allocator_init(&stack, buf, sizeof buf);
    void *a = stack_allocator_alloc(&stack, 8, 8);
    void *b = stack_allocator_alloc(&stack, 8, 8);
    stack_allocator_free(&stack, a); // ここで assert が失敗する → テストも失敗扱いになる
}
```

cuno はテストを 1 つずつ別プロセスで実行しているので、異常終了を「期待どおり」と判定する仕組みとは相性が良いはず。

他の言語・ツールでは次のように書ける。

- Rust：`#[should_panic(expected = "...")]`
- GoogleTest：`EXPECT_DEATH(statement, "正規表現")`

expected:

```c
cuno_test_aborts("free out of order aborts") {
    ...
    stack_allocator_free(&stack, a);
}
```

標準エラー出力に特定のメッセージが出ることも確かめられると、狙った `assert` で止まったのか、別の原因でクラッシュしたのかを区別できる。

```c
cuno_test_aborts("free out of order aborts", "stack->last") {
    ...
}
```

考慮が必要そうな点：

- `release` プロファイルでは `assert` が無効になる（`debug-assertions = false`）ので、異常終了しない。そのときはテストを失敗ではなくスキップ扱いにしてほしい
- Windows でデバッグ版の C ランタイムを使う場合、`assert` の失敗時にダイアログが表示されることがある。テストの実行が止まらないよう、cuno 側で抑止してほしい
