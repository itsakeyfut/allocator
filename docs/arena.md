# Arena Allocator（線形アロケータ / バンプアロケータ）

ヘッダ：`include/allocator/arena.h`

## 概念

1 つの大きな領域を、先頭から順に切り出していくだけのアロケータ。
「次に切り出す位置」（`offset`）を 1 つ持ち、確保のたびにそれを前へ進める（bump する）。
個別の解放はできない。使い終わったら `arena_reset` で全部まとめて捨てる。

## 図

```
buf                                                      buf + cap
| A |pad| B | C |..................空き.....................|
                ^ offset（次に切り出す位置）
```

- `A`、`B`、`C` は確保した領域。`pad` はアラインメントのためのパディング
- 確保：`offset` を「パディング + サイズ」だけ進める
- 解放：個別にはしない。`reset` で `offset = 0` に戻す

## 計算量

| 操作 | 計算量 |
| --- | --- |
| 確保 | O(1) |
| 個別の解放 | なし |
| 全解放（reset） | O(1) |
| mark / rewind | O(1) |

## 長所と短所

**長所**
- 最速クラス。確保は足し算と比較だけ
- 外部断片化が起きない（空きは常に末尾の 1 か所だけ）
- 確保した順にメモリ上に並ぶので、キャッシュの局所性が高い
- 解放し忘れが起きない（まとめて捨てるので）

**短所**
- 個別に解放できない。寿命がそろったデータにしか使えない
- 長生きするデータが 1 つ混ざると、その Arena 全体を捨てられなくなる
- 容量を超えたら確保に失敗する（このライブラリの Arena は伸びない）

## 用途

- **ゲームエンジン**：1 フレームだけ使う一時データ。フレームの最後に `reset` する（フレームアロケータ）
- **コンパイラ**：1 ファイル分のトークンや AST をまとめて確保し、コンパイルが終わったら一括で捨てる
- **サーバ**：1 リクエストの処理中だけ使うデータ。レスポンスを返したら捨てる
- **一時作業領域**：関数の中だけで使う作業用メモリ。`mark` / `rewind` で関数の出口で巻き戻す

## 実例

- Zig：`std.heap.FixedBufferAllocator`（固定バッファの Arena。このライブラリの Arena に最も近い）、`std.heap.ArenaAllocator`（足りなくなると領域を追加する Arena）
- Rust：`bumpalo`
- LLVM / Clang：`BumpPtrAllocator`（AST などの確保に使われている）

## 一時スコープ（mark / rewind）

`arena_mark` で現在の `offset` を記録し、`arena_rewind` でそこへ戻す。
mark より後に確保したものだけがまとめて解放され、mark より前に確保したものは残る。

```
mark = arena_mark(&arena);          | kept |
                                    |      ^ mark
tmp = arena_alloc(&arena, ...);     | kept | tmp |
arena_rewind(&arena, mark);         | kept |
```

mark は入れ子にできる。内側から順に rewind する（スタックと同じ順序）。

## API

| 関数 / マクロ | 説明 |
| --- | --- |
| `void arena_init(Arena *arena, void *buf, size_t cap)` | `buf` から `cap` バイトを切り分ける Arena を初期化する。`buf` は `nullptr` でもよいが、そのときは `cap` は 0 |
| `void *arena_alloc(Arena *arena, size_t size, size_t align)` | `align` 境界にそろった `size` バイトを確保する。足りなければ `nullptr`。`size == 0` も `nullptr`。中身は初期化されない |
| `void *arena_alloc_array(Arena *arena, size_t count, size_t size, size_t align)` | `count` 個 × `size` バイトを確保する。掛け算が溢れたら `nullptr` |
| `void arena_reset(Arena *arena)` | すべての確保を捨てる |
| `ArenaMark arena_mark(const Arena *arena)` | 現在位置を記録する |
| `void arena_rewind(Arena *arena, ArenaMark mark)` | 記録した位置まで戻す |
| `ARENA_NEW(arena, T)` | 型 `T` 1 個分を確保し、`T *` で返す |
| `ARENA_NEW_ARRAY(arena, T, count)` | 型 `T` を `count` 個分確保し、`T *` で返す |
| `Allocator arena_interface(Arena *arena)` | 共通インタフェースとして使う（[interface.md](interface.md)） |

**契約**（破ると `assert` で止まる）
- `arena` は `nullptr` でないこと
- `align` は 2 の累乗であること
- `arena_rewind` に渡す mark は、その Arena で、現在位置より前に取ったものであること

**失敗しても状態は変わらない**：`arena_alloc` が `nullptr` を返したとき、`offset` は変わらない。

**ライフタイム**：`reset` / `rewind` の後、解放された範囲を指すポインタはすべて無効になる。
同じ領域が次の確保で再利用されるので、古いポインタ経由で書き込むと別のデータを壊す。

## 実装メモ

- **不変条件**：`offset <= cap`。`buf[0, offset)` が使用中、`buf[offset, cap)` が空き
- **パディングはアドレスで計算する**：`offset` ではなく、実際のアドレス `buf + offset` に対して計算する。呼び出し側の `buf` 自体がそろっているとは限らないため（例：`raw + 1` を渡された場合）
- **アドレスは整数で計算する**：`(uintptr_t)buf + offset` のように整数で足す。`buf` が `nullptr` のとき、ポインタのまま `nullptr + 0` を計算すると C では未定義動作になる（UBSan が `applying zero offset to null pointer` と報告する）
- **溢れの検査**：`offset + padding` と `start + size` をそれぞれ `ckd_add` で検査してから `cap` と比べる。`size` に `SIZE_MAX` を渡されても、足し算が折り返して小さな値になり、容量内と誤判定することはない
- **ASan では検出できない**：ASan から見るとバッキングメモリ全体が 1 つの確保済み領域なので、確保した A からはみ出して B を壊しても報告されない。対策は ASan の手動ポイズニング（`ASAN_POISON_MEMORY_REGION`）で、cuno がサニタイザに対応したら追加する
