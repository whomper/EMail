# EMail's test corpus

The rigs and the speed rows run on mail like a user's, not only on small made-up messages (guidelines
1.7, decided 10 Dec 2026). Every case is made here by `tests/corpus/mkcorpus.py`, written to match
real mail of its kind. Nothing comes from anyone's mailbox: the names are made up, and the pictures are
drawn by the script. So every case can be committed and shared under EMail's licence.

```
python3 tests/corpus/mkcorpus.py DIR    # writes DIR/NN-name.eml
```

| Case | Kind | Size | What it exercises |
|---|---|---|---|
| `01-photos.eml` | heavy | 1.3 MB | six JPEG photos attached: the attachment rows, the body read past them |
| `02-thread.eml` | heavy | 31 KB | a thread of 25 replies, each quoting the whole of the last: 25 quote depths and their colours |
| `03-newsletter.eml` | typical | 50 KB | an HTML newsletter, `multipart/alternative` with `related`: three inline pictures by `cid`, links |
| `04-hebrew.eml` | typical | 7 KB | Hebrew HTML in UTF-8, quoted-printable, with English words and numbers: right-to-left layout |
| `05-reply.eml` | typical | 1 KB | an everyday plain-text reply: a quote, a signature, a link |
| `06-pictures.eml` | heavy | 0.8 MB | six pictures attached: a 1200 x 900 PNG, a small PNG with a clear ground, an animated GIF, an 800 x 600 GIF of 256 colours, a progressive 1280 x 960 JPEG and a small one: the picture viewer (`view_test.py`) |

## Where they run

- **The speed rig** (`tests/hatari/speed.py`, from 2.43): the six cases sit at the foot of its Inbox, dated
  August 2026. Each has a row named with its case and kind, "corpus, heavy: photos (Shift+Home)" and so
  on. The base of a paired run is timed on the same mail, since the rig, not the program, writes it.
- **The other rigs** keep their own messages, each made for what it checks: `tests/mail` holds the Hebrew
  and windows-1255 samples, and `screenshots.py` the showcase's mail.
- **The unit and fuzz tests** keep their small made-up inputs (`tests/unit.c`, `tests/fuzz`).
