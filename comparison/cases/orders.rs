use aes_gcm::{
    Aes256Gcm, KeyInit, Nonce,
    aead::{Aead, AeadCore, OsRng, Payload},
};
use hkdf::Hkdf;
use ml_dsa::{Generate, Keypair, MlDsa65, Signer, SigningKey, Verifier};
use ml_kem::{
    MlKem768,
    kem::{Decapsulate, Encapsulate, Kem},
};
use rusqlite::Connection;
use sha2::Sha256;

const LABEL: &[u8] = b"TITUS/1:ML-KEM-768+HKDF-SHA256+AES-256-GCM";

fn cipher(secret: &[u8]) -> Aes256Gcm {
    let mut key = [0; 32];
    Hkdf::<Sha256>::new(None, secret)
        .expand(LABEL, &mut key)
        .expect("32-byte key");
    Aes256Gcm::new((&key).into())
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let db = Connection::open_in_memory()?;
    db.execute("CREATE TABLE orders (kem BLOB, nonce BLOB, box BLOB)", [])?;
    let author = SigningKey::<MlDsa65>::generate();
    let public = author.verifying_key();
    let (recipient, address) = MlKem768::generate_keypair();
    let order = "42 | 2 carnets";
    let proof = author.sign(order.as_bytes());

    for received in [order, "42 | 20 carnets"] {
        if public.verify(received.as_bytes(), &proof).is_err() {
            println!("REFUS | {received}");
            continue;
        }
        let (kem, secret) = address.encapsulate();
        let nonce = Aes256Gcm::generate_nonce(&mut OsRng);
        let aad = [LABEL, kem.as_slice()].concat();
        let payload = Payload {
            msg: received.as_bytes(),
            aad: &aad,
        };
        let sealed = cipher(&secret).encrypt(&nonce, payload)?;
        db.execute(
            "INSERT INTO orders VALUES (?, ?, ?)",
            (kem.as_slice(), nonce.as_slice(), sealed),
        )?;
    }

    let mut query = db.prepare("SELECT kem, nonce, box FROM orders")?;
    type Entry = (Vec<u8>, [u8; 12], Vec<u8>);
    let rows = query
        .query_map([], |row| row.try_into())?
        .collect::<rusqlite::Result<Vec<Entry>>>()?;
    println!("{}", rows.len());
    for (kem, nonce, sealed) in rows {
        let aad = [LABEL, &kem].concat();
        let secret = recipient.decapsulate(kem.as_slice().try_into()?);
        let payload = Payload {
            msg: &sealed,
            aad: &aad,
        };
        let plain = cipher(&secret).decrypt(&Nonce::from(nonce), payload)?;
        println!("{}", String::from_utf8(plain)?);
    }
    Ok(())
}
