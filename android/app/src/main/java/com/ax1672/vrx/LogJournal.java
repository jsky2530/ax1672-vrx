// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.*;
/** Filesystem-only cumulative journal. Existing split logs are migrated once. */
final class LogJournal implements Closeable {
 private final File directory,current;private Writer writer;
 LogJournal(File directory){this.directory=directory;current=new File(directory,"vrx-combined.jsonl");}
 File path(){return current;}
 private void open() throws IOException {
  if(!directory.isDirectory()&&!directory.mkdirs())throw new IOException("로그 폴더 생성 실패");
  if(!current.exists()){
   File[] old=directory.listFiles((dir,name)->name.endsWith(".jsonl"));if(old==null)old=new File[0];Arrays.sort(old,Comparator.comparing(File::getName));
   File staging=new File(directory,"vrx-combined.merging");
   try(FileOutputStream out=new FileOutputStream(staging)){for(File file:old){try(InputStream in=new FileInputStream(file)){copy(in,out);}if(needsNewline(file))out.write('\n');}out.getFD().sync();}
   if(!staging.renameTo(current))throw new IOException("통합 로그 생성 실패");
   File archive=new File(directory,"legacy");if(archive.isDirectory()||archive.mkdirs())for(File file:old)file.renameTo(new File(archive,file.getName()));
  }
  // A process killed mid-write must not concatenate the next event onto its tail.
  boolean newline=needsNewline(current);
  writer=new OutputStreamWriter(new FileOutputStream(current,true),StandardCharsets.UTF_8);if(newline)writer.write('\n');
 }
 private static boolean needsNewline(File file)throws IOException{if(file.length()==0)return false;try(RandomAccessFile in=new RandomAccessFile(file,"r")){in.seek(in.length()-1);return in.read()!='\n';}}
 synchronized void append(String json)throws IOException{if(writer==null)open();writer.write(json);writer.write('\n');writer.flush();}
 synchronized File[] files(){return current.isFile()?new File[]{current}:new File[0];}
 synchronized File snapshot(File directory)throws IOException{
  if(writer!=null)writer.flush();
  if(!directory.isDirectory()&&!directory.mkdirs())throw new IOException("내보내기 폴더 생성 실패");
  File[] cached=directory.listFiles();if(cached!=null){Arrays.sort(cached,(a,b)->Long.compare(b.lastModified(),a.lastModified()));for(int i=19;i<cached.length;i++)cached[i].delete();}
  File result=File.createTempFile("vrx-log-"+new SimpleDateFormat("yyyyMMdd-HHmmss",Locale.US).format(new Date())+"-",".jsonl",directory);
  try(InputStream in=new FileInputStream(current);OutputStream out=new FileOutputStream(result)){copy(in,out);}catch(IOException e){result.delete();throw e;}return result;
 }
 static void copy(InputStream in,OutputStream out)throws IOException{byte[] bytes=new byte[32768];int n;while((n=in.read(bytes))!=-1)out.write(bytes,0,n);}
 public synchronized void close()throws IOException{if(writer!=null){try{writer.close();}finally{writer=null;}}}
}
