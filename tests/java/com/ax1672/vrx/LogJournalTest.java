package com.ax1672.vrx;
import java.io.*;
import java.nio.file.*;
public class LogJournalTest {
 public static void main(String[] args)throws Exception{
  File base=Files.createTempDirectory("vrx-journal-test").toFile(),dir=new File(base,"logs"),exports=new File(base,"exports");dir.mkdirs();
  Files.writeString(new File(dir,"vrx-20261220-100000-old.jsonl").toPath(),"{\"old\":1}\n");Files.writeString(new File(dir,"vrx-20261220-110000-old.jsonl").toPath(),"{\"old\":2}");
  LogJournal log=new LogJournal(dir);log.append("{\"new\":3}");String first=Files.readString(log.path().toPath());assert first.equals("{\"old\":1}\n{\"old\":2}\n{\"new\":3}\n");
  File snapshot=log.snapshot(exports);assert Files.readString(snapshot.toPath()).equals(first);log.close();
  log=new LogJournal(dir);log.append("{\"new\":4}");assert Files.readString(log.path().toPath()).equals(first+"{\"new\":4}\n");assert Files.readString(snapshot.toPath()).equals(first);
  String large="{\"payload\":\""+"x".repeat(1024*1024)+"\"}";for(int i=0;i<11;i++)log.append(large);assert log.path().length()>10*1024*1024;assert log.files().length==1;
  assert new File(dir,"legacy").list().length==2;log.close();
  // Simulate a pre-existing journal with an incomplete final record.
  Files.writeString(log.path().toPath(),"partial");log=new LogJournal(dir);log.append("{\"restart\":true}");assert Files.readString(log.path().toPath()).equals("partial\n{\"restart\":true}\n");log.close();
  try(var files=Files.walk(base.toPath())){files.sorted(java.util.Comparator.reverseOrder()).forEach(p->{try{Files.delete(p);}catch(IOException e){throw new RuntimeException(e);}});}
  System.out.println("PASS: migration, restart without duplication, immutable export, >10 MB single journal, partial-tail separator");
 }
}
